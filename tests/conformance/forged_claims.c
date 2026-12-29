/* What a claim says of the order of the blocks and of the constants that a loop
   keeps in registers, each rule broken by one thing that is wrong. The code is
   the generator's own and right, so only the claim can be refused, and it must
   be for the reason of that rule: a later one would often refuse it too, but
   from what it reads where nothing may be. Nothing here runs. */
#include "../ir_tables.h"
#include "backend/native/native.h"
#include <stdio.h>
static unsigned judged;
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s, claim %u\n", __LINE__, #x, judged); \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
/* A loop that keeps one constant of 64 bits, set before it. */
static const char source[] =
    "fn f(k:u64)->u64{let mut s=0 let mut i=0 while i<k{"
    "s=wrapping_mul(s^i,0x9e3779b97f4a7c15) "
    "if s>0x1234567890abcdef{s=s^0x9e3779b97f4a7c15} i=i+1} s}"
    "fn main()->u64{f(9)}";
enum { MOST = 16 };
static void refuses(Witness *w, const Claim *c, const char *reason) {
  const bool accepted = witness_function(w, 0, c);
  const char *said = accepted ? "accepted" : witness_reason(w);
  if (accepted || strcmp(said, reason))
    fprintf(stderr, "%s\n", said);
  REQUIRE(!accepted && !strcmp(said, reason));
  judged++;
}
static void forged(void *context, unsigned function, Claim *made) {
  if (function)
    return;
  const IR *p = context;
  Layout layout;
  layout_all(p, &layout);
  Witness *w = witness_open(p, &layout);
  REQUIRE(w && made->turn && made->blocks > 2 && made->blocks < MOST &&
          made->nsteady == 1);
  /* One place more than there are blocks, without code. A block that no turn
     names would lie there. */
  uint32_t block[MOST + 1], turn[MOST];
  memcpy(block, made->block, (made->blocks + 1) * sizeof *block);
  block[made->blocks + 1] = block[made->blocks];
  memcpy(turn, made->turn, made->blocks * sizeof *turn);
  Steady steady[2] = {made->steady[0], made->steady[0]};
  Claim claim = *made;
  claim.block = block;
  claim.turn = turn;
  claim.steady = steady;
  REQUIRE(witness_function(w, 0, &claim));
  static const char order[] = "a claim puts the blocks in no order",
                    taken[] = "a claim puts a constant where something else is",
                    entry[] = "the first block expects something";
  /* A block named at two places, in the stead of each other one. */
  for (uint32_t n = 1; n < claim.blocks; n++)
    for (uint32_t k = 0; k < claim.blocks; k++) {
      const uint32_t was = turn[n];
      if (k == n)
        continue;
      turn[n] = turn[k];
      refuses(w, &claim, order);
      turn[n] = was;
    }
  /* Two constants for one register, though they are the same. */
  claim.nsteady = 2;
  refuses(w, &claim, taken);
  claim.nsteady = 1;
  /* Nothing has set it where the function begins. */
  REQUIRE(steady[0].first == 1);
  steady[0].first = 0;
  refuses(w, &claim, entry);
  steady[0].first = 1;
  REQUIRE(witness_function(w, 0, &claim));
  witness_close(w);
}
int main(void) {
  Error e;
  Program *p = compile((const unsigned char *)source, strlen(source), &e);
  REQUIRE(p);
  Observer o = {.context = &p->ir, .claimed = forged};
  Object object;
  REQUIRE(emit_observed(p, find_target("x86_64-linux"), &object, &e, &o) &&
          !o.repeated && judged);
  free_object(&object);
  release(p);
  printf("claims refused: %u\n", judged);
  return 0;
}
