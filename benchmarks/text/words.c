/* The reference of words.ery: the same loop over the bytes of chunks of 64 KiB,
   with the same checked sums left to the unsigned arithmetic of C. */
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
static int blank(unsigned char c) { return c == 32 || (c >= 9 && c <= 13); }
int main(void) {
  static unsigned char buffer[65536];
  uint64_t total = 0, lines = 0, words = 0;
  int inside = 0;
  for (;;) {
    ssize_t got = read(0, buffer, sizeof buffer);
    if (got < 0)
      return 1;
    if (!got)
      break;
    for (ssize_t i = 0; i < got; i++) {
      unsigned char c = buffer[i];
      lines += c == 10;
      if (blank(c))
        inside = 0;
      else {
        words += !inside;
        inside = 1;
      }
    }
    total += (uint64_t)got;
  }
  printf("%llu %llu %llu\n", (unsigned long long)lines,
         (unsigned long long)words, (unsigned long long)total);
  return 0;
}
