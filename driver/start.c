#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include "start.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
extern char **environ;
/* The environment of a program that is started here. A setting goes as it stands
   in the environment of this process, and the first of a name is the one that
   counts. What is fixed is left out where a person named it as a setting. */
enum { STORE_ENV_ROOM = 4096 + 18, ENTRIES = 4 + SETTINGS_ALLOWED };
typedef struct {
  char store[STORE_ENV_ROOM];
  char *entry[ENTRIES];
} Environment;
static char *entry_of(const char *name) {
  const size_t n = strlen(name);
  for (char **e = environ; e && *e; e++)
    if (!strncmp(*e, name, n) && (*e)[n] == '=')
      return *e;
  return NULL;
}
/* Built before fork(). */
static void build_env(const Given *given, Environment *out) {
  const Allowed *a = given->allowed;
  unsigned n = 0;
  if (!a || !setting_allowed(a, "PATH"))
    out->entry[n++] = "PATH=/usr/bin:/bin";
  if (!a || !setting_allowed(a, "LC_ALL"))
    out->entry[n++] = "LC_ALL=C";
  for (unsigned k = 0; a && k < a->settings; k++) {
    char *entry = entry_of(a->setting[k]);
    if (entry)
      out->entry[n++] = entry;
  }
  const char *dir = given->store ? getenv("ERYDAN_STORE_DIR") : NULL;
  if (dir && *dir && strlen(dir) < STORE_ENV_ROOM - 18) {
    snprintf(out->store, sizeof out->store, "ERYDAN_STORE_DIR=%s", dir);
    out->entry[n++] = out->store;
  }
  out->entry[n] = NULL;
}
static volatile sig_atomic_t running;
static void pass_on(int signal_) {
  if (running > 0)
    kill((pid_t)running, signal_);
}
static int status_of(int status) {
  return WIFEXITED(status) ? WEXITSTATUS(status) : 121;
}
static void drop_once(const char *path, const char *once) {
  if (once) {
    unlink(path);
    rmdir(once);
  }
}
pid_t start_program(const char *path, char **arguments, int count,
                    const char *once, const Given *given,
                    const sigset_t *child_mask, bool own_group) {
  char **args = calloc((size_t)count + 2, sizeof *args);
  Environment env;
  build_env(given, &env);
  int ends[2];
  if (!args || pipe(ends)) {
    free(args);
    drop_once(path, once);
    return -1;
  }
  fcntl(ends[0], F_SETFD, FD_CLOEXEC);
  fcntl(ends[1], F_SETFD, FD_CLOEXEC);
  args[0] = (char *)path;
  for (int k = 0; k < count; k++)
    args[k + 1] = arguments[k];
  const pid_t child = fork();
  if (!child) {
    if (own_group)
      setpgid(0, 0);
    if (child_mask)
      sigprocmask(SIG_SETMASK, child_mask, NULL);
    execve(path, args, env.entry);
    _exit(126);
  }
  close(ends[1]);
  char unused;
  while (read(ends[0], &unused, 1) < 0 && errno == EINTR) {
  }
  close(ends[0]);
  drop_once(path, once);
  free(args);
  return child;
}
int run_program(const char *path, char **arguments, int count,
                const char *once, const Given *given) {
  /* A signal for this process is for the program, whose status is then the
     answer. One from a terminal reaches it by itself, and twice is once. */
  struct sigaction to = {.sa_handler = pass_on}, before[2];
  sigemptyset(&to.sa_mask);
  sigset_t both, usual;
  sigemptyset(&both);
  sigaddset(&both, SIGTERM);
  sigaddset(&both, SIGINT);
  sigprocmask(SIG_BLOCK, &both, &usual);
  const pid_t child =
      start_program(path, arguments, count, once, given, &usual, false);
  if (child < 0) {
    sigprocmask(SIG_SETMASK, &usual, NULL);
    return 126;
  }
  running = child;
  sigaction(SIGTERM, &to, &before[0]);
  sigaction(SIGINT, &to, &before[1]);
  sigprocmask(SIG_SETMASK, &usual, NULL);
  int status = 126 << 8;
  while (waitpid(child, &status, 0) < 0 && errno == EINTR) {
  }
  running = 0;
  sigaction(SIGTERM, &before[0], NULL);
  sigaction(SIGINT, &before[1], NULL);
  return status_of(status);
}
static long long milliseconds(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (long long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}
/* Takes what is there to read. False at the end, or if nothing is there now. */
static bool more_output(const Job *job, int from, size_t *n, bool *full) {
  char lost[4096];
  const bool kept = *n < job->room;
  const ssize_t got = kept ? read(from, job->output + *n, job->room - *n)
                           : read(from, lost, sizeof lost);
  if (got > 0 && kept)
    *n += (size_t)got;
  else if (got > 0)
    *full = job->exact;
  return got > 0 || (got < 0 && errno == EINTR);
}
Ran run_job(const Job *job, size_t *n, int *status) {
  Environment env;
  build_env(&job->given, &env);
  int ends[2];
  *n = 0;
  if (pipe(ends))
    return RAN_NOT;
  fcntl(ends[0], F_SETFD, FD_CLOEXEC);
  const pid_t child = fork();
  if (!child) {
    const int none = open("/dev/null", O_RDONLY);
    if (setpgid(0, 0) || none < 0 || dup2(none, 0) < 0 ||
        dup2(ends[1], 1) < 0 || (!job->exact && dup2(ends[1], 2) < 0) ||
        (job->directory && chdir(job->directory)))
      _exit(126);
    if (ends[1] > 2)
      close(ends[1]);
    if (none > 2)
      close(none);
    execve(job->arguments[0], job->arguments, env.entry);
    _exit(126);
  }
  close(ends[1]);
  if (child < 0) {
    close(ends[0]);
    return RAN_NOT;
  }
  const long long until = milliseconds() + job->milliseconds;
  int raw = 0;
  bool ended = false, open_ = true, full = false;
  while (!ended && !full && milliseconds() < until) {
    struct pollfd p = {ends[0], POLLIN, 0};
    if (open_ && poll(&p, 1, 10) > 0) {
      open_ = more_output(job, ends[0], n, &full);
      if (open_)
        continue;
    } else if (!open_)
      nanosleep(&(struct timespec){0, 1000000}, NULL);
    ended = waitpid(child, &raw, WNOHANG) == child;
  }
  kill(-child, SIGKILL); /* also what it may have left behind */
  if (!ended)
    while (waitpid(child, &raw, 0) < 0 && errno == EINTR) {
    }
  /* It may have printed and ended since the last look. */
  if (ended && open_ && !fcntl(ends[0], F_SETFL, O_NONBLOCK))
    while (!full && more_output(job, ends[0], n, &full)) {
    }
  close(ends[0]);
  *status = status_of(raw);
  return full ? RAN_TOO_MUCH : ended ? RAN : RAN_OUT_OF_TIME;
}
Ran run_limited(const char *path, unsigned limit, char *output, size_t room,
                size_t *n, int *status, const Given *given) {
  char *arguments[] = {(char *)path, NULL};
  return run_job(&(Job){.arguments = arguments,
                        .milliseconds = limit,
                        .output = output,
                        .room = room,
                        .given = *given},
                 n, status);
}
