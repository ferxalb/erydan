/* All that ery-build does with the host: files, the output directory and its
   lock, processes and the tools of the system. */
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _XOPEN_SOURCE 700
#include "../../driver/sha256.h"
#include "build.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

bool failed(const char *what, const char *of) {
  fprintf(stderr, "ery-build: %s: %s\n", of, what);
  return false;
}
bool resolve(const Build *b, const char *path, char out[4096]) {
  const bool product = !strncmp(path, "@/", 2);
  int n;
  if (path[0] == '/')
    n = snprintf(out, 4096, "%s", path);
  else
    n = snprintf(out, 4096, "%s/%s", product ? b->out : b->root,
                 product ? path + 2 : path);
  return n > 0 && n < 4096;
}
unsigned char *load(const char *path, size_t most, size_t *n) {
  const int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0)
    return NULL;
  struct stat st;
  unsigned char *bytes = NULL;
  size_t size = 0, have = 0;
  if (!fstat(fd, &st) && S_ISREG(st.st_mode) && st.st_size >= 0 &&
      (uintmax_t)st.st_size <= most) {
    size = (size_t)st.st_size;
    bytes = malloc(size + 1);
  }
  while (bytes && have < size) {
    const ssize_t got = read(fd, bytes + have, size - have);
    if (got < 0 && errno == EINTR)
      continue;
    if (got <= 0)
      break;
    have += (size_t)got;
  }
  close(fd);
  if (!bytes || have < size) {
    free(bytes);
    return NULL;
  }
  bytes[size] = 0;
  *n = size;
  return bytes;
}
Digest digest_of(const void *bytes, size_t n) {
  char hex[65];
  sha256_hex(bytes, n, hex);
  Digest d = {{0}};
  for (unsigned k = 0; k < 64; k++)
    d.w[k / 16] = d.w[k / 16] << 4 |
                  (uint64_t)(hex[k] <= '9' ? hex[k] - '0' : hex[k] - 'a' + 10);
  return d;
}
Digest file_digest(const char *path) {
  size_t n;
  unsigned char *bytes = load(path, FILE_BYTES, &n);
  Digest d = {{0}};
  if (bytes)
    d = digest_of(bytes, n);
  free(bytes);
  return d;
}
static bool same_bytes(const char *a, const char *b) {
  size_t n, m;
  unsigned char *x = load(a, FILE_BYTES, &n), *y = load(b, FILE_BYTES, &m);
  const bool same = x && y && n == m && !memcmp(x, y, n);
  free(x);
  free(y);
  return same;
}
bool publish(const char *made, const char *to, bool runs) {
  struct stat st;
  if (lstat(made, &st) || !S_ISREG(st.st_mode))
    return failed("the tool made no file", to);
  /* The same bytes stay as they are, with their time, if they can be used. */
  struct stat there;
  if (!lstat(to, &there) && S_ISREG(there.st_mode) &&
      (!runs || (there.st_mode & 0100)) && same_bytes(made, to))
    return !unlink(made) || failed("cannot remove", made);
  if (chmod(made, runs ? 0700 : 0600) || rename(made, to))
    return failed("cannot publish", to);
  return true;
}
bool store(const Build *b, const char *path, const void *bytes, size_t n) {
  char temporary[4096];
  size_t have;
  unsigned char *old = load(path, FILE_BYTES, &have);
  const bool same = old && have == n && !memcmp(old, bytes, n);
  free(old);
  if (same)
    return true;
  snprintf(temporary, sizeof temporary, "%s/store", b->scratch);
  const int fd = open(temporary, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
  if (fd < 0)
    return failed("cannot write", path);
  const unsigned char *at = bytes;
  while (n) {
    const ssize_t done = write(fd, at, n);
    if (done < 0 && errno == EINTR)
      continue;
    if (done <= 0)
      break;
    at += done;
    n -= (size_t)done;
  }
  if (close(fd) || n || rename(temporary, path)) {
    unlink(temporary);
    return failed("cannot write", path);
  }
  return true;
}
/* A directory of the user that nobody else may write. What is in it is run and
   linked, and no digest beside it could tell who put it there. */
static bool private_directory(const char *path) {
  if (mkdir(path, 0700) && errno != EEXIST)
    return failed("cannot make the directory", path);
  struct stat st;
  if (lstat(path, &st) || !S_ISDIR(st.st_mode) || st.st_uid != geteuid() ||
      (st.st_mode & 022))
    return failed("not a directory that only its owner writes", path);
  return true;
}
bool make_directories(const Build *b, const char *product) {
  char path[4096];
  if (!resolve(b, product, path))
    return false;
  for (char *s = path + strlen(b->out) + 1; (s = strchr(s, '/')); s++) {
    *s = 0;
    const bool ok = private_directory(path);
    *s = '/';
    if (!ok)
      return false;
  }
  return true;
}
/* Takes away the files of a scratch directory and then it. No link is
   followed, and it has no directories. */
static void remove_scratch(const char *path) {
  const int fd = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  DIR *d = fd < 0 ? NULL : fdopendir(fd);
  if (!d) {
    if (fd >= 0)
      close(fd);
    return;
  }
  for (struct dirent *e = readdir(d); e; e = readdir(d))
    if (strcmp(e->d_name, ".") && strcmp(e->d_name, ".."))
      unlinkat(fd, e->d_name, 0);
  closedir(d);
  rmdir(path);
}
static int lock_fd = -1;
/* What the lock file of an output directory holds, so that a directory with a
   file of that name is not taken for one. tooling/bootstrap.sh writes it too.
 */
#define MARK "ery-build 1\n"
static unsigned entries_of(const char *path) {
  DIR *d = opendir(path);
  unsigned n = 0;
  while (d && readdir(d))
    n++;
  if (d)
    closedir(d);
  return n;
}
bool open_output(Build *b, const char *out) {
  char path[4096], full[PATH_MAX]; /* realpath may write all of that */
  if (!private_directory(out) || !realpath(out, full) ||
      strlen(full) >= sizeof b->out)
    return failed("cannot be used", out);
  memcpy(b->out, full, strlen(full) + 1);
  snprintf(path, sizeof path, "%s/lock", b->out);
  struct stat st;
  /* Only an empty directory becomes one of this kind. The second look is for a
     build that made the lock in the meantime. */
  if (lstat(path, &st) && entries_of(b->out) != 2 && lstat(path, &st))
    return failed("has files and is no directory of ery-build", b->out);
  lock_fd = open(path, O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
  struct flock all = {.l_type = F_WRLCK, .l_whence = SEEK_SET};
  int got = -1;
  while (lock_fd >= 0 && (got = fcntl(lock_fd, F_SETLKW, &all)) &&
         errno == EINTR && !interrupted()) {
  }
  if (got)
    return failed("cannot be locked", b->out);
  char mark[sizeof MARK];
  const ssize_t marked = pread(lock_fd, mark, sizeof mark, 0);
  /* An empty lock is one that was just made: nothing else can be there. */
  if (!marked && entries_of(b->out) == 3
          ? write(lock_fd, MARK, sizeof MARK - 1) != (ssize_t)(sizeof MARK - 1)
          : marked != (ssize_t)(sizeof MARK - 1) ||
                memcmp(mark, MARK, sizeof MARK - 1))
    return failed("has files and is no directory of ery-build", b->out);
  /* Under the lock, any scratch there is that of a build that was stopped. */
  DIR *d = opendir(b->out);
  for (struct dirent *e = d ? readdir(d) : NULL; e; e = readdir(d))
    if (!strncmp(e->d_name, ".work-", 6)) {
      snprintf(path, sizeof path, "%s/%s", b->out, e->d_name);
      remove_scratch(path);
    }
  if (d)
    closedir(d);
  snprintf(b->scratch, sizeof b->scratch, "%s/.work-XXXXXX", b->out);
  return mkdtemp(b->scratch) || failed("cannot make a scratch directory", out);
}
void close_output(Build *b) {
  if (b->scratch[0])
    remove_scratch(b->scratch);
  if (lock_fd >= 0)
    close(lock_fd);
  lock_fd = -1;
}

static volatile sig_atomic_t stopped;
static volatile sig_atomic_t running; /* the group of the tool that runs */
static void stop(int signal) {
  (void)signal;
  stopped = 1;
  if (running > 0)
    kill(-(pid_t)running, SIGKILL);
}
bool interrupted(void) { return stopped != 0; }
void watch_signals(void) {
  struct sigaction action;
  memset(&action, 0, sizeof action);
  action.sa_handler = stop;
  sigemptyset(&action.sa_mask);
  sigaction(SIGINT, &action, NULL);
  sigaction(SIGTERM, &action, NULL);
  sigaction(SIGHUP, &action, NULL);
}
/* How a tool ended that did not succeed. One that was killed says nothing. */
static void tell_end(const char *tool, int status) {
  char how[64];
  if (WIFSIGNALED(status))
    snprintf(how, sizeof how, "was ended by signal %d", WTERMSIG(status));
  else
    snprintf(how, sizeof how, "ended with status %d", WEXITSTATUS(status));
  failed(how, tool);
}
bool run_tool(Build *b, char *const *args, char *said, size_t room) {
  int ends[2] = {-1, -1};
  if (interrupted() || (said && pipe(ends)))
    return false;
  char temporary[2400], developer[1200];
  snprintf(temporary, sizeof temporary, "TMPDIR=%s",
           b->scratch[0] ? b->scratch : ".");
  snprintf(developer, sizeof developer, "DEVELOPER_DIR=%s",
           getenv("DEVELOPER_DIR") ? getenv("DEVELOPER_DIR") : "");
  char *env[] = {"PATH=/usr/bin:/bin",
                 "LC_ALL=C",
                 "ZERO_AR_DATE=1",
                 temporary,
                 getenv("DEVELOPER_DIR") ? developer : NULL,
                 NULL};
  b->processes++;
  const pid_t child = fork();
  if (child == 0) {
    if (setpgid(0, 0) || chdir(b->root))
      _exit(126);
    if (said &&
        (dup2(ends[1], STDOUT_FILENO) < 0 || close(ends[0]) || close(ends[1])))
      _exit(126);
    execve(args[0], args, env);
    _exit(127);
  }
  if (said)
    close(ends[1]);
  if (child < 0) {
    if (said)
      close(ends[0]);
    return failed("cannot be started", args[0]);
  }
  setpgid(child, child); /* before a signal can ask for the group */
  running = (sig_atomic_t)child;
  if (stopped)
    kill(-child, SIGKILL);
  size_t have = 0;
  if (said) {
    /* One line, far below what a pipe holds. */
    for (;;) {
      struct pollfd ready = {ends[0], POLLIN, 0};
      const int got = poll(&ready, 1, TOOL_SECONDS * 1000);
      if (got < 0 && errno == EINTR && !stopped)
        continue;
      if (got <= 0)
        break;
      const ssize_t n = read(ends[0], said + have, room - 1 - have);
      if (n <= 0)
        break;
      have += (size_t)n;
    }
    close(ends[0]);
    while (have && said[have - 1] == '\n')
      have--;
    said[have] = 0;
  }
  struct timespec start, now;
  clock_gettime(CLOCK_MONOTONIC, &start);
  long pause = 100000;
  int status = 0;
  bool expired = false;
  pid_t got;
  while ((got = waitpid(child, &status, WNOHANG)) == 0 ||
         (got < 0 && errno == EINTR)) {
    clock_gettime(CLOCK_MONOTONIC, &now);
    if (now.tv_sec - start.tv_sec >= TOOL_SECONDS) {
      if (!expired)
        failed("ran out of time", args[0]);
      expired = true;
      kill(-child, SIGKILL);
    }
    nanosleep(&(struct timespec){0, pause}, NULL);
    pause = pause < 2000000 ? pause * 2 : 4000000;
  }
  running = 0;
  kill(-child, SIGKILL); /* nothing that it started stays */
  if (got != child)
    return failed("cannot be waited for", args[0]);
  if (status && !expired && !stopped)
    tell_end(args[0], status);
  return !status && !stopped;
}

static bool look(Tool *t) {
  struct stat st;
  if (stat(t->path, &st) || !S_ISREG(st.st_mode))
    return false;
  t->size = (long long)st.st_size;
#ifdef __APPLE__
  t->seconds = (long long)st.st_mtimespec.tv_sec;
  t->nanoseconds = (long long)st.st_mtimespec.tv_nsec;
#else
  t->seconds = (long long)st.st_mtim.tv_sec;
  t->nanoseconds = (long long)st.st_mtim.tv_nsec;
#endif
  return true;
}
#ifdef __APPLE__
static bool unchanged(const Tool *recorded) {
  Tool now = *recorded;
  return look(&now) && now.size == recorded->size &&
         now.seconds == recorded->seconds &&
         now.nanoseconds == recorded->nanoseconds;
}
bool has_openssl(void) { return false; } /* the system has TLS of its own */
static void selection(char selected[1024], char developer[1024]) {
  const ssize_t n = readlink("/var/db/xcode_select_link", selected, 1023);
  selected[n > 0 ? n : 0] = 0;
  const char *d = getenv("DEVELOPER_DIR");
  snprintf(developer, 1024, "%s", d ? d : "");
}
static bool ask_xcrun(Build *b, const char *a, const char *c, char out[1024]) {
  char *args[] = {"/usr/bin/xcrun", "--sdk",   "macosx",
                  (char *)a,        (char *)c, NULL};
  return run_tool(b, args, out, 1024) && out[0] == '/';
}
static Digest settings_of(const char *sdk) {
  char path[1100];
  snprintf(path, sizeof path, "%s/SDKSettings.json", sdk);
  return file_digest(path);
}
bool find_tools(Build *b, bool confirm) {
  Toolchain now;
  memset(&now, 0, sizeof now);
  selection(now.selected, now.developer);
  const Toolchain *t = &b->tools;
  if (!confirm && b->have_tools && !strcmp(t->selected, now.selected) &&
      !strcmp(t->developer, now.developer) && unchanged(&t->cc) &&
      unchanged(&t->ar) && unchanged(&t->ld)) {
    const Digest settings = settings_of(t->sdk);
    if (!memcmp(&settings, &t->sdk_settings, sizeof settings))
      return true;
  }
  b->have_tools = ask_xcrun(b, "--find", "clang", now.cc.path) &&
                  ask_xcrun(b, "--find", "ar", now.ar.path) &&
                  ask_xcrun(b, "--find", "ld", now.ld.path) &&
                  ask_xcrun(b, "--show-sdk-path", NULL, now.sdk) &&
                  look(&now.cc) && look(&now.ar) && look(&now.ld);
  if (!b->have_tools)
    return failed("no compiler, linker and SDK", "xcrun");
  now.sdk_settings = settings_of(now.sdk);
  b->tools = now;
  b->confirmed = true;
  return true;
}
#else
/* Linux has its tools and the files of its C library in fixed places. So
   nothing is asked of a process, and no path comes from the record of a build.
 */
#define LIBC_VERSION "/usr/include/features.h"
#define OPENSSL_VERSION "/usr/include/openssl/opensslv.h"
bool has_openssl(void) {
  static const char *const places[] = {"/usr/lib/x86_64-linux-gnu/libssl.so",
                                       "/usr/lib64/libssl.so",
                                       "/usr/lib/libssl.so"};
  bool library = false;
  for (size_t k = 0; k < sizeof places / sizeof *places; k++)
    library |= !access(places[k], R_OK);
  return library && !access(OPENSSL_VERSION, R_OK);
}
/* The headers that state the versions stand for those of the system, which the
   compiler does not name as inputs, as the settings of the SDK do on macOS. */
static Digest settings_of(const Build *b) {
  const Digest libc = file_digest(LIBC_VERSION);
  if (!b->openssl)
    return libc;
  const Digest both[] = {libc, file_digest(OPENSSL_VERSION)};
  return digest_of(both, sizeof both);
}
bool find_tools(Build *b, bool confirm) {
  (void)confirm;
  Toolchain now = {.cc.path = "/usr/bin/cc",
                   .ar.path = "/usr/bin/ar",
                   .ld.path = "/usr/bin/ld"};
  b->have_tools = look(&now.cc) && look(&now.ar) && look(&now.ld) &&
                  !access(LIBC_VERSION, R_OK);
  if (!b->have_tools)
    return failed("no cc, ar, ld and headers of a C library", "/usr");
  now.sdk_settings = settings_of(b);
  b->tools = now;
  b->confirmed = true;
  return true;
}
#endif
