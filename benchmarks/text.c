/* Runs the programs that read 100 MB of text from standard input, each as made
   by every given build of erydan, in turn.

     bench_text SOURCE_DIR WORK_DIR ROUNDS ERYDAN [ERYDAN...]

   words.ery counts lines, words and bytes, matching.ery the lines with a word,
   by a search for each line, and tooling/erydan/digest.ery is SHA-256.
   counting.ery gives what words.ery does by the operations of std::text, and
   only the last build makes it, as an older one may not have them. All use the
   native backend of the host. The input is made by a fixed generator. The first
   round is not counted, the order rotates, and the outputs of all builds have
   to be equal. WORK_DIR has to be empty. */
#define _GNU_SOURCE
#define _DARWIN_C_SOURCE
#include "watch.h"
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
enum { SIDES = 6, ROUNDS_LAST = 99, DEADLINE_MS = 60000, SIZE = 100000000 };
static Watch watch;
static double now(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}
static _Noreturn void stop(const char *what) {
  fprintf(stderr, "bench_text: %s\n", what);
  exit(1);
}
static int order(const void *a, const void *b) {
  double x = *(const double *)a, y = *(const double *)b;
  return (x > y) - (x < y);
}
/* Lines of a log: a number, a level and one to twelve words. */
static void input(const char *path) {
  static const char *const word[] = {"request", "from", "worker",  "a",
                                     "cache",   "of",   "timeout", "closed",
                                     "stream",  "the",  "table",   "index",
                                     "retried", "in",   "session", "user"};
  static const char *const level[] = {"info", "debug", "warn", "info",
                                      "info", "debug", "info", "error"};
  FILE *f = fopen(path, "wbx");
  if (!f)
    stop("the work directory has to be empty");
  uint64_t x = 88172645463325252u;
  long size = 0;
  for (unsigned line = 0; size < SIZE; line++) {
    x ^= x << 13, x ^= x >> 7, x ^= x << 17;
    char text[256];
    int n = snprintf(text, sizeof text, "%u %s", line, level[x & 7]);
    for (unsigned k = 0, words = 1 + (x >> 3) % 12; k < words; k++)
      n += snprintf(text + n, sizeof text - (size_t)n, " %s",
                    word[x >> (8 + 4 * k) & 15]);
    text[n++] = '\n';
    if (n > SIZE - size)
      n = (int)(SIZE - size);
    if (fwrite(text, 1, (size_t)n, f) != (size_t)n)
      stop("input");
    size += n;
  }
  if (fclose(f))
    stop("input");
}
static double run(char *const *arguments, const char *from, const char *to) {
  int in = open(from, O_RDONLY | O_CLOEXEC),
      out = open(to, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
  if (in < 0 || out < 0)
    stop("streams");
  double start = now();
  pid_t child = watch_start(&watch, DEADLINE_MS);
  if (child < 0)
    stop("fork");
  if (!child) {
    char *environment[] = {"PATH=/usr/bin:/bin", NULL};
    if (dup2(in, 0) < 0 || dup2(out, 1) < 0)
      _exit(126);
    execve(arguments[0], arguments, environment);
    _exit(127);
  }
  int which = 0;
  struct rusage used;
  if (watch_end(&watch, &which, &used) != WATCH_DONE)
    stop(arguments[0]);
  double took = now() - start;
  close(in), close(out);
  return took;
}
static size_t whole(const char *path, char *to, size_t room) {
  FILE *f = fopen(path, "rb");
  size_t n = f ? fread(to, 1, room, f) : 0;
  if (!f || fclose(f) || !n)
    stop("output");
  return n;
}
int main(int argc, char **argv) {
  const int sides = argc - 4, rounds = argc > 3 ? atoi(argv[3]) : 0;
  if (sides < 1 || sides > SIDES || rounds < 1 || rounds > ROUNDS_LAST)
    stop("SOURCE_DIR WORK_DIR ROUNDS ERYDAN [ERYDAN...]");
  if (!watch_open())
    stop("signals");
  static const char *const source[] = {
      "benchmarks/text/words.ery", "benchmarks/text/matching.ery",
      "tooling/erydan/digest.ery", "benchmarks/text/counting.ery"};
  static const char *const name[] = {"words", "matching", "digest", "counting"};
  char data[4096], result[4096], log[4096];
  snprintf(data, sizeof data, "%s/input", argv[2]);
  snprintf(result, sizeof result, "%s/output", argv[2]);
  snprintf(log, sizeof log, "%s/log", argv[2]);
  input(data);
  puts("program   build  median ms     min ms  to the first");
  for (int n = 0; n < 4; n++) {
    /* An older build has no `count_words`, so only the last one has a row. */
    const int from = n == 3 ? sides - 1 : 0, some = sides - from;
    char file[4096], out[SIDES][4096], first[256], other[256];
    static double took[SIDES][ROUNDS_LAST];
    double middle[SIDES];
    size_t length = 0;
    snprintf(file, sizeof file, "%s/%s", argv[1], source[n]);
    for (int s = from; s < sides; s++) {
      snprintf(out[s], sizeof out[s], "%s/%s%d", argv[2], name[n], s);
      char *build[] = {argv[4 + s], "build", file,   "--host",
                       "--app",     "--out", out[s], NULL};
      run(build, "/dev/null", log);
    }
    for (int r = -1; r < rounds; r++)
      for (int k = 0; k < some; k++) {
        const int s = from + (k + r + 1) % some;
        char *program[] = {out[s], NULL};
        const double t = run(program, data, result);
        const size_t size = whole(result, length ? other : first, 256);
        if (length && (size != length || memcmp(first, other, size)))
          stop("the outputs differ");
        length = size;
        if (r >= 0)
          took[s][r] = t;
      }
    for (int s = from; s < sides; s++) {
      qsort(took[s], (size_t)rounds, sizeof **took, order);
      middle[s] = took[s][rounds / 2];
      printf("%-9s %5d %10.1f %10.1f %13.3f\n", name[n], s, middle[s],
             took[s][0], middle[s] / middle[from]);
    }
    printf("%-9s output %.*s", name[n], (int)length, first);
  }
  return 0;
}
