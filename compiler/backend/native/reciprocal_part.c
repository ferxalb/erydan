/* The multipliers of reciprocal.c in Erydan: tooling/erydan/multiplier.ery.
   `stage` makes it with reciprocal.c, and nothing chooses between them while it
   runs. The witness finds the divisor again from what either gives. */
#include "backend/native/reciprocal.h"
#ifdef ERYDAN_NATIVE_PARTS
#include "multiplier_part.h"
#include "part.h"
#define ASK(result, name, ...) ran(ery_##name(__VA_ARGS__, &(result)))
#else
#include "multiplier_part.c"
#define ASK(result, name, ...) (result) = erydan_##name(__VA_ARGS__)
#endif
/* What the part answers. Without a multiplier, and for what it refuses, the
   division stays one. */
enum { NO_MULTIPLIER, ONE_WORD, ONE_BIT_MORE, FOR_THE_NEXT };
static uint64_t asked(unsigned bits, uint64_t d, uint64_t carry,
                      Reciprocal *out) {
  uint64_t made[2] = {0}, kind = NO_MULTIPLIER;
  ASK(kind, multiplier_of, bits, d, carry, made, 2);
  if (kind < ONE_WORD || kind > FOR_THE_NEXT)
    return NO_MULTIPLIER;
  *out = (Reciprocal){.multiplier = made[0],
                      .shift = (unsigned)made[1],
                      .extra = kind == ONE_BIT_MORE};
  return kind;
}
bool reciprocal(unsigned bits, uint64_t d, Reciprocal *out) {
  return asked(bits, d, 0, out) != NO_MULTIPLIER;
}
bool reciprocal_word(unsigned bits, uint64_t d, Reciprocal *out, bool *next) {
  const uint64_t kind = asked(bits, d, 1, out);
  if (kind == NO_MULTIPLIER)
    return false;
  *next = kind == FOR_THE_NEXT;
  return true;
}
