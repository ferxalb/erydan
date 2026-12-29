/* Runs the programs that read text from standard input, each as made by every
   given build of erydan, in turn.

     bench_text [--size BYTES] [--no-linker] [--cc CC]...
                SOURCE_DIR WORK_DIR ROUNDS ERYDAN [ERYDAN...]

   The input has 100,000,000 bytes unless --size says otherwise. --no-linker
   builds by the writer of Linux executables. Each --cc adds a row that runs
   beside the builds: words.c or matching.c made by that C compiler at -O2.

   words.ery counts lines, words and bytes, matching.ery the lines with a word,
   by a search for each line, and tooling/erydan/digest.ery is SHA-256.
   counting.ery gives what words.ery does by the operations of std::text, and
   only the last build makes it, as an older one may not have them. All use the
   native backend of the host. The input is made by a fixed generator. The first
   round is not counted, the order rotates, and the outputs of all builds have
   to be equal. WORK_DIR has to be empty. */
#define _GNU_SOURCE
#define _DARWIN_C_SOURCE
#include "rss.h"
#include "watch.h"
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
enum { SIDES = 6, COMPILERS = 2, ROUNDS_LAST = 99, DEADLINE_MS = 60000 };
static long size_asked = 100000000;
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
  for (unsigned line = 0; size < size_asked; line++) {
    x ^= x << 13, x ^= x >> 7, x ^= x << 17;
    char text[256];
    int n = snprintf(text, sizeof text, "%u %s", line, level[x & 7]);
    for (uint64_t k = 0, words = 1 + (x >> 3) % 12; k < words; k++)
      n += snprintf(text + n, sizeof text - (size_t)n, " %s",
                    word[x >> (8 + 4 * k) & 15]);
    text[n++] = '\n';
    if (n > size_asked - size)
      n = (int)(size_asked - size);
    if (fwrite(text, 1, (size_t)n, f) != (size_t)n)
      stop("input");
    size += n;
  }
  if (fclose(f))
    stop("input");
}
static double run(char *const *arguments, const char *from, const char *to,
                  long *memory) {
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
  *memory = peak_kib(&used);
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
  char *cc[COMPILERS];
  int compilers = 0;
  bool direct = false;
  while (argc > 1 && !strncmp(argv[1], "--", 2)) {
    if (!strcmp(argv[1], "--no-linker"))
      direct = true, argc--, argv++;
    else if (!strcmp(argv[1], "--size") && argc > 2) {
      char *end;
      size_asked = strtol(argv[2], &end, 10);
      if (*end || size_asked < 1 || size_asked > 1000000000)
        stop("--size is from 1 to 1000000000 bytes");
      argc -= 2, argv += 2;
    } else if (!strcmp(argv[1], "--cc") && argc > 2 && compilers < COMPILERS) {
      cc[compilers++] = argv[2];
      argc -= 2, argv += 2;
    } else
      stop("unknown option");
  }
  const int sides = argc - 4, rounds = argc > 3 ? atoi(argv[3]) : 0;
  if (sides < 1 || sides > SIDES || rounds < 1 || rounds > ROUNDS_LAST)
    stop("[--size BYTES] [--no-linker] [--cc CC]... SOURCE_DIR WORK_DIR ROUNDS "
         "ERYDAN [ERYDAN...]");
  if (!watch_open())
    stop("signals");
  static const char *const source[] = {
      "benchmarks/text/words.ery", "benchmarks/text/matching.ery",
      "tooling/erydan/digest.ery", "benchmarks/text/counting.ery"};
  static const char *const reference[] = {"benchmarks/text/words.c",
                                          "benchmarks/text/matching.c"};
  static const char *const name[] = {"words", "matching", "digest", "counting"};
  char data[4096], result[4096], log[4096];
  snprintf(data, sizeof data, "%s/input", argv[2]);
  snprintf(result, sizeof result, "%s/output", argv[2]);
  snprintf(log, sizeof log, "%s/log", argv[2]);
  input(data);
  puts("program   build  median ms     min ms  to the first   peak KiB");
  for (int n = 0; n < 4; n++) {
    /* An older build has no `count_words`, so only the last one has a row. */
    const int from = n == 3 ? sides - 1 : 0,
              last = sides + (n < 2 ? compilers : 0), some = last - from;
    char file[4096], out[SIDES + COMPILERS][4096], first[256], other[256];
    static double took[SIDES + COMPILERS][ROUNDS_LAST];
    double middle[SIDES + COMPILERS];
    long memory[SIDES + COMPILERS] = {0}, peak;
    size_t length = 0;
    snprintf(file, sizeof file, "%s/%s", argv[1], source[n]);
    for (int s = from; s < last; s++) {
      snprintf(out[s], sizeof out[s], "%s/%s%d", argv[2], name[n], s);
      if (s < sides) {
        char *build[] = {
            argv[4 + s], "build", file,   "--host",
            "--app",     "--out", out[s], direct ? "--no-linker" : NULL,
            NULL};
        run(build, "/dev/null", log, &peak);
      } else {
        char own[4096];
        snprintf(own, sizeof own, "%s/%s", argv[1], reference[n]);
        char *build[] = {cc[s - sides], "-std=c17", "-O2", own,
                         "-o",          out[s],     NULL};
        run(build, "/dev/null", log, &peak);
      }
    }
    for (int r = -1; r < rounds; r++)
      for (int k = 0; k < some; k++) {
        const int s = from + (k + r + 1) % some;
        char *program[] = {out[s], NULL};
        const double t = run(program, data, result, &peak);
        const size_t size = whole(result, length ? other : first, 256);
        if (length && (size != length || memcmp(first, other, size)))
          stop("the outputs differ");
        length = size;
        if (r >= 0) {
          took[s][r] = t;
          memory[s] = peak_more(memory[s], peak);
        }
      }
    for (int s = from; s < last; s++) {
      char who[24];
      if (s < sides)
        snprintf(who, sizeof who, "%d", s);
      else
        snprintf(who, sizeof who, "C%d", s - sides);
      qsort(took[s], (size_t)rounds, sizeof **took, order);
      middle[s] = took[s][rounds / 2];
      printf("%-9s %5s %10.1f %10.1f %13.3f %10s\n", name[n], who, middle[s],
             took[s][0], middle[s] / middle[from],
             peak_text(memory[s], (char[24]){0}));
    }
    printf("%-9s output %.*s", name[n], (int)length, first);
  }
  return 0;
}
