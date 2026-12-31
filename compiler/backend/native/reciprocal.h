#ifndef NATIVE_RECIPROCAL_H
#define NATIVE_RECIPROCAL_H
#include <stdbool.h>
#include <stdint.h>
/* x / d is (x * multiplier >> bits) >> shift for every x of `bits` bits. With
   `extra` the multiplier has one bit more than a word, and 2^bits is missing
   from the number here. */
typedef struct {
  uint64_t multiplier;
  unsigned shift;
  bool extra;
} Reciprocal;
/* For any d of `bits` bits, from 2 to 64, but 0 and powers of two. */
bool reciprocal(unsigned bits, uint64_t d, Reciprocal *);
/* The same for a machine that adds a carry. Where a multiplier of one word is
   too large for some x, the one below it does with x + 1 for x: x / d is
   ((x + 1) * multiplier >> bits) >> shift. Then `next` is true, and the
   multiplier has the bits of a word in either case. */
bool reciprocal_word(unsigned bits, uint64_t d, Reciprocal *, bool *next);
#endif
