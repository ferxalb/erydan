/* Two-process contention helper for std_store (ADR 038).
   Usage:
     store_race lock <dir> <ready_file> <release_file>
     store_race race <exe> <dir>
*/
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _DEFAULT_SOURCE
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>
static int hold_lock(const char *dir, const char *ready, const char *release) {
  int dfd = open(dir, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
  if (dfd < 0)
    return 10;
  int lfd = openat(dfd, "snapshot.lock",
                   O_WRONLY | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
  if (lfd < 0 || flock(lfd, LOCK_EX) != 0)
    return 11;
  int rfd = open(ready, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
  if (rfd < 0)
    return 12;
  close(rfd);
  for (int i = 0; i < 1000; i++) {
    if (access(release, F_OK) == 0)
      break;
    usleep(5000);
  }
  close(lfd);
  close(dfd);
  return 0;
}
static int run_race(const char *exe, const char *dir) {
  int p[2];
  if (pipe(p) != 0)
    return 20;
  if (setenv("ERYDAN_STORE_DIR", dir, 1) != 0)
    return 21;
  pid_t pid[2];
  for (int k = 0; k < 2; k++) {
    pid[k] = fork();
    if (pid[k] < 0)
      return 22;
    if (pid[k] == 0) {
      close(p[1]);
      char ch;
      if (read(p[0], &ch, 1) < 0)
        _exit(98);
      close(p[0]);
      char *arg = k == 0 ? "A" : "B";
      char *argv[] = {(char *)exe, "race", arg, NULL};
      execv(exe, argv);
      _exit(99);
    }
  }
  close(p[0]);
  if (write(p[1], "GO", 2) != 2)
    return 23;
  close(p[1]);
  int st[2], ok = 0, loser = 0;
  for (int k = 0; k < 2; k++) {
    if (waitpid(pid[k], &st[k], 0) != pid[k] || !WIFEXITED(st[k]))
      return 24;
    int rc = WEXITSTATUS(st[k]);
    if (rc == 0)
      ok++;
    else if (rc == 3 || rc == 4)
      loser++;
    else {
      fprintf(stderr, "unexpected worker status %d\n", rc);
      return 25;
    }
  }
  if (ok != 1 || loser != 1) {
    fprintf(stderr, "expected 1 winner and 1 busy/conflict, got %d/%d\n", ok,
            loser);
    return 26;
  }
  return 0;
}
int main(int argc, char **argv) {
  if (argc == 5 && !strcmp(argv[1], "lock"))
    return hold_lock(argv[2], argv[3], argv[4]);
  if (argc == 4 && !strcmp(argv[1], "race"))
    return run_race(argv[2], argv[3]);
  return 2;
}
