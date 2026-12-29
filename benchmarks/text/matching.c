/* The reference of matching.ery: a search for each line with memchr and
   memmem, in chunks of 1 MiB. */
#define _GNU_SOURCE
#define _DARWIN_C_SOURCE
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
int main(void) {
  static char buffer[1048576];
  size_t held = 0;
  uint64_t total = 0;
  for (;;) {
    if (held == sizeof buffer)
      return 3;
    ssize_t got = read(0, buffer + held, sizeof buffer - held);
    if (got < 0)
      return 1;
    size_t full = held + (size_t)got, at = 0;
    if (!got) {
      total += memmem(buffer, full, "error", 5) != NULL;
      break;
    }
    while (at < full) {
      char *end = memchr(buffer + at, 10, full - at);
      if (!end)
        break;
      total += memmem(buffer + at, (size_t)(end - (buffer + at)), "error", 5) !=
               NULL;
      at = (size_t)(end - buffer) + 1;
    }
    held = full - at;
    memmove(buffer, buffer + at, held);
  }
  printf("%llu\n", (unsigned long long)total);
  return 0;
}
