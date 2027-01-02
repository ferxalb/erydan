#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _XOPEN_SOURCE 700 /* P_tmpdir */
#include "watch.h"
#include "project.h"
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
enum {
  WATCH_MAX = 256,
  POLL_NS = 50000000L,
  DEBOUNCE_NS = 50000000L,
  STOP_STEPS = 200,
  STOP_STEP_NS = 10000000L
};
typedef struct {
  char path[PATH_ROOM];
  uint64_t dev, ino, size;
  long long mtime_sec, mtime_nsec;
} Watched;
typedef struct {
  Watched file[WATCH_MAX];
  size_t count;
} Snapshot;
static volatile sig_atomic_t stop_requested;
static void on_stop(int signal_) {
  (void)signal_;
  stop_requested = 1;
}
static int compare_watched(const void *a, const void *b) {
  const Watched *x = a, *y = b;
  return strcmp(x->path, y->path);
}
static bool is_ery_name(const char *name) {
  const size_t n = strlen(name);
  return name[0] != '.' && n > 4 && !strcmp(name + n - 4, ".ery");
}
static void dir_of(const char *entry, char out[PATH_ROOM]) {
  const char *slash = strrchr(entry, '/');
  if (!slash) {
    out[0] = '.';
    out[1] = 0;
  } else if (slash == entry) {
    out[0] = '/';
    out[1] = 0;
  } else {
    size_t n = (size_t)(slash - entry);
    if (n >= PATH_ROOM)
      n = PATH_ROOM - 1;
    memcpy(out, entry, n);
    out[n] = 0;
  }
}
static void record_file(Snapshot *s, const char *path) {
  if (s->count >= WATCH_MAX)
    return;
  for (size_t k = 0; k < s->count; k++)
    if (!strcmp(s->file[k].path, path))
      return;
  struct stat st;
  if (lstat(path, &st) || !S_ISREG(st.st_mode))
    return;
  Watched *w = &s->file[s->count++];
  snprintf(w->path, sizeof w->path, "%s", path);
  w->dev = (uint64_t)st.st_dev;
  w->ino = (uint64_t)st.st_ino;
  w->size = (uint64_t)st.st_size;
#ifdef __APPLE__
  w->mtime_sec = (long long)st.st_mtimespec.tv_sec;
  w->mtime_nsec = (long long)st.st_mtimespec.tv_nsec;
#else
  w->mtime_sec = (long long)st.st_mtim.tv_sec;
  w->mtime_nsec = (long long)st.st_mtim.tv_nsec;
#endif
}
static void scan_dir(Snapshot *s, const char *directory) {
  DIR *d = opendir(directory);
  if (!d)
    return;
  const bool is_dot = !strcmp(directory, ".");
  const bool is_root = !strcmp(directory, "/");
  struct dirent *entry;
  while ((entry = readdir(d)) != NULL && s->count < WATCH_MAX) {
    if (!is_ery_name(entry->d_name))
      continue;
    char full[PATH_ROOM];
    int wrote = is_dot    ? snprintf(full, sizeof full, "%s", entry->d_name)
                : is_root ? snprintf(full, sizeof full, "/%s", entry->d_name)
                          : snprintf(full, sizeof full, "%s/%s", directory,
                                     entry->d_name);
    if (wrote > 0 && (size_t)wrote < sizeof full)
      record_file(s, full);
  }
  closedir(d);
}
static void take_snapshot(Snapshot *s, const char *entry, bool project) {
  char directory[PATH_ROOM];
  s->count = 0;
  if (project)
    record_file(s, "ery.toml");
  dir_of(entry, directory);
  scan_dir(s, directory);
  record_file(s, entry);
  if (s->count > 1)
    qsort(s->file, s->count, sizeof *s->file, compare_watched);
}
static bool same_snapshot(const Snapshot *a, const Snapshot *b) {
  if (a->count != b->count)
    return false;
  for (size_t k = 0; k < a->count; k++) {
    const Watched *x = &a->file[k], *y = &b->file[k];
    if (strcmp(x->path, y->path) || x->dev != y->dev || x->ino != y->ino ||
        x->size != y->size || x->mtime_sec != y->mtime_sec ||
        x->mtime_nsec != y->mtime_nsec)
      return false;
  }
  return true;
}
static void pause_ns(long nsec) {
  const struct timespec t = {0, nsec};
  nanosleep(&t, NULL);
}
static void note(const char *message) {
  fprintf(stderr, "[ery dev] %s\n", message);
  fflush(stderr);
}
static void reap_if_done(pid_t *child, bool announce) {
  if (*child <= 0)
    return;
  int st = 0;
  const pid_t got = waitpid(*child, &st, WNOHANG);
  if (got == *child) {
    *child = -1;
    if (announce) {
      if (WIFEXITED(st))
        fprintf(stderr, "[ery dev] exited (status %d)\n", WEXITSTATUS(st));
      else if (WIFSIGNALED(st))
        fprintf(stderr, "[ery dev] stopped (signal %d)\n", WTERMSIG(st));
      fflush(stderr);
    }
  }
}
static void stop_child(pid_t *child) {
  if (*child <= 0)
    return;
  reap_if_done(child, false);
  if (*child <= 0)
    return;
  const pid_t pid = *child;
  if (kill(-pid, SIGTERM) < 0 && errno == ESRCH) {
    *child = -1;
    return;
  }
  int st = 0;
  for (int k = 0; k < STOP_STEPS; k++) {
    if (waitpid(pid, &st, WNOHANG) == pid) {
      *child = -1;
      return;
    }
    pause_ns(STOP_STEP_NS);
  }
  kill(-pid, SIGKILL);
  while (waitpid(pid, &st, 0) < 0 && errno == EINTR) {
  }
  *child = -1;
}
static bool build_once(const WatchSpec *spec, bool reload, char dir[64],
                       char bin[80], Given *given, const char **entry_out) {
  memcpy(dir, P_tmpdir "/ery-XXXXXX", sizeof(P_tmpdir "/ery-XXXXXX"));
  if (!mkdtemp(dir)) {
    note("cannot create temporary directory");
    return false;
  }
  snprintf(bin, 80, "%s/program", dir);
  if (!spec->build(spec->context, bin, reload, given, entry_out)) {
    unlink(bin);
    rmdir(dir);
    return false;
  }
  return true;
}
static pid_t spawn_child(const char *bin, const char *dir, char **arguments,
                         int count, const Given *given) {
  sigset_t both, usual;
  sigemptyset(&both);
  sigaddset(&both, SIGINT);
  sigaddset(&both, SIGTERM);
  sigprocmask(SIG_BLOCK, &both, &usual);
  const pid_t pid =
      start_program(bin, arguments, count, dir, given, &usual, true);
  sigprocmask(SIG_SETMASK, &usual, NULL);
  return pid;
}
int watch_run(const WatchSpec *spec, char **arguments, int count) {
  Snapshot *current = calloc(1, sizeof *current);
  Snapshot *next = calloc(1, sizeof *next);
  if (!current || !next) {
    free(current);
    free(next);
    note("allocation failed");
    return 1;
  }
  stop_requested = 0;
  struct sigaction to = {.sa_handler = on_stop}, before[2];
  sigemptyset(&to.sa_mask);
  sigaction(SIGINT, &to, &before[0]);
  sigaction(SIGTERM, &to, &before[1]);
  const char *entry = spec->entry;
  take_snapshot(current, entry, spec->project);
  pid_t child = -1;
  char dir[64], bin[80];
  Given given = {0};
  if (build_once(spec, false, dir, bin, &given, &entry)) {
    child = spawn_child(bin, dir, arguments, count, &given);
    if (child > 0)
      note("running (watching for changes)");
    else
      note("failed to start program");
  } else {
    note("build failed, waiting for changes");
  }
  while (!stop_requested) {
    reap_if_done(&child, true);
    pause_ns(POLL_NS);
    if (stop_requested)
      break;
    take_snapshot(next, entry, spec->project);
    if (same_snapshot(current, next))
      continue;
    pause_ns(DEBOUNCE_NS);
    if (stop_requested)
      break;
    take_snapshot(next, entry, spec->project);
    Snapshot *tmp = current;
    current = next;
    next = tmp;
    const bool had_child = child > 0;
    const char *updated = entry;
    if (!build_once(spec, true, dir, bin, &given, &updated)) {
      note(had_child ? "build failed, keeping previous process"
                     : "build failed, waiting for changes");
      continue;
    }
    entry = updated;
    if (stop_requested) {
      unlink(bin);
      rmdir(dir);
      break;
    }
    stop_child(&child);
    child = spawn_child(bin, dir, arguments, count, &given);
    if (child > 0)
      note(had_child ? "restarted" : "running");
    else
      note("failed to start program");
  }
  stop_child(&child);
  sigaction(SIGINT, &before[0], NULL);
  sigaction(SIGTERM, &before[1], NULL);
  free(current);
  free(next);
  return 0;
}
