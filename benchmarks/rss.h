#ifndef RSS_H
#define RSS_H
/* Peak resident memory as the benchmarks report it, in KiB. A host that gives
   no value gives PEAK_UNMEASURED, which is printed as a word and never as a
   number, so that it is not read as a process that used no memory. On Linux the
   value of a child also holds what the process had before execve, which is a
   floor for a small program. */
#include <stdio.h>
#include <sys/resource.h>
#define PEAK_UNMEASURED (-1L)
/* What getrusage or wait4 left in ru_maxrss. It is in bytes on macOS and in KiB
   on the other hosts. A value below 1 KiB is rounded up. */
static inline long peak_kib(const struct rusage *used) {
  long n = used->ru_maxrss;
  if (n <= 0)
    return PEAK_UNMEASURED;
#ifdef __APPLE__
  n = n / 1024 + (n % 1024 != 0);
#endif
  return n;
}
/* The largest of samples, from 0 before the first. One sample without a value
   leaves the whole without one. */
static inline long peak_more(long so_far, long sample) {
  if (so_far < 0 || sample < 0)
    return PEAK_UNMEASURED;
  return sample > so_far ? sample : so_far;
}
/* The number, or "unmeasured" for no sample and for one without a value. */
static inline const char *peak_text(long kib, char out[24]) {
  if (kib <= 0)
    return "unmeasured";
  snprintf(out, 24, "%ld", kib);
  return out;
}
#endif
