/* The multiplier that divides by a constant, for the generator alone. The
   witness finds the divisor again from it and does not see this. */
#include "backend/native/reciprocal.h"
/* 2^(bits + k) / d, for 2^k below d, by long division. The quotient has at most
   `bits` bits. */
static uint64_t divide(unsigned bits, unsigned k, uint64_t d, uint64_t *rest) {
  uint64_t q = 0, r = UINT64_C(1) << k;
  if (bits == 64 && d <= UINT32_MAX) /* two digits of 32 bits */
    for (unsigned n = 0; n < 2; n++) {
      r <<= 32;
      q = q << 32 | r / d;
      r %= d;
    }
  else
    for (unsigned n = 0; n < bits; n++) {
      bool top = r >> 63;
      r <<= 1;
      q <<= 1;
      if (top || r >= d) {
        r -= d;
        q |= 1;
      }
    }
  *rest = r;
  return q;
}
static bool powerless(uint64_t d) { return d > 2 && d & (d - 1); }
/* The quotient of 2^(bits + k) by d, with 2^k the greatest power below d.
   Whether the number above it is a multiplier: rounding up costs d - rest, of
   which 2^k is allowed. */
static bool rounds_up(unsigned bits, uint64_t d, Reciprocal *down) {
  unsigned k = 0;
  while (k < 63 && UINT64_C(2) << k < d)
    k++;
  uint64_t rest, q = divide(bits, k, d, &rest);
  *down = (Reciprocal){.multiplier = q, .shift = k};
  return d - rest <= UINT64_C(1) << k;
}
bool reciprocal(unsigned bits, uint64_t d, Reciprocal *out) {
  if (!powerless(d))
    return false;
  if (rounds_up(bits, d, out)) {
    out->multiplier++;
    return true;
  }
  /* One bit more, which always suffices: what is allowed is now 2^(k+1), and
     that is above d. The next digit of the quotient is 0, since the rest is
     below d - 2^k and so below d / 2. The top bit is left out of the number.
   */
  out->multiplier = (2 * out->multiplier + 1) & UINT64_MAX >> (64 - bits);
  out->shift++;
  out->extra = true;
  return true;
}
bool reciprocal_word(unsigned bits, uint64_t d, Reciprocal *out, bool *next) {
  if (!powerless(d))
    return false;
  /* If the number above it is none, the rest is below d - 2^k. That is below
     2^k, and no more may be lost where x + 1 is multiplied. */
  *next = !rounds_up(bits, d, out);
  out->multiplier += !*next;
  return true;
}
