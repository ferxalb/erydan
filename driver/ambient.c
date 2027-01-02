#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#else
#define _DEFAULT_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include "ambient.h"
#include <errno.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <sys/random.h>
#endif
/* A system gives at most this much at once, and all of it or nothing. */
enum { AT_ONCE = 256 };
static bool fill(void *context, unsigned char *to, size_t n) {
  (void)context;
  while (n) {
    const size_t some = n < AT_ONCE ? n : AT_ONCE;
    if (!getentropy(to, some)) {
      to += some;
      n -= some;
    } else if (errno != EINTR)
      return false;
  }
  return true;
}
static uint64_t now(void *context) {
  (void)context;
  const uint64_t second = UINT64_C(1000000000);
  struct timespec t;
  if (clock_gettime(CLOCK_REALTIME, &t) || t.tv_sec < 0 ||
      (uint64_t)t.tv_sec >= UINT64_MAX / second)
    return 0;
  return (uint64_t)t.tv_sec * second + (uint64_t)t.tv_nsec;
}
/* One that was not permitted is not told from one that is not there. */
static Moved setting(void *context, const char *name, unsigned char *to,
                     size_t room) {
  const char *value =
      setting_allowed((const Allowed *)context, name) ? getenv(name) : NULL;
  if (!value)
    return (Moved){OUTCOME_MISSING, 0};
  const size_t n = strlen(value);
  if (n > ARGUMENT_BYTES)
    return (Moved){OUTCOME_LARGE, 0};
  if (n > room)
    return (Moved){OUTCOME_SMALL, n};
  if (n)
    memcpy(to, value, n);
  return (Moved){OUTCOME_OK, n};
}
Ambient host_facts(const Allowed *a) {
  return (Ambient){.context = (void *)(uintptr_t)a,
                   .fill = a->random ? fill : NULL,
                   .now = a->time ? now : NULL,
                   .setting = a->settings ? setting : NULL};
}
