/* Puts the wide part of one loop before another loop and asks the witness about
   it, for the suites of wide loops. The code is well formed, so what the witness
   says depends only on what it means for the other loop. The file that includes
   this one has REQUIRE. */
#ifndef ERYDAN_GRAFT_H
#define ERYDAN_GRAFT_H
#include "backend/native/native.h"
#include <stdio.h>
#include <string.h>
/* The wide part of one loop before another, which does something else. Neither
   function has a jump over the place where it goes. */
typedef struct {
  unsigned char code[WIDE_BYTES + 32];
  uint32_t size;
  Widened say;
} Part;
static uint32_t end_of(const Claim *made) {
  uint32_t end = made->widened->at;
  while (made->code[end] != 0x0f || made->code[end + 1] != 0x85)
    end++;
  return end + 6 + made->code[end + 2] + 256u * made->code[end + 3];
}
static Part part;
static void cut(void *context, unsigned function, Claim *made) {
  (void)context;
  if (function)
    return;
  REQUIRE(made->nwidened == 1);
  part.say = *made->widened;
  part.size = end_of(made) - part.say.at;
  REQUIRE(part.size <= WIDE_BYTES);
  memcpy(part.code, made->code + part.say.at, part.size);
}
static bool accepted;
static char refusal[96]; /* why it was not, or "" */
static void graft(void *context, unsigned function, Claim *made) {
  if (function)
    return;
  unsigned char code[2048];
  uint32_t block[16];
  Link links[16];
  /* Without a wide part of its own. */
  uint32_t at = made->block[1], own = 0;
  if (made->nwidened) {
    at = made->widened->at;
    own = end_of(made) - at;
  } else if (made->code[at - 2] == 0xeb)
    at -= 2;
  REQUIRE(made->size + part.size <= sizeof code && made->blocks < 16 &&
          made->nlinks <= 16);
  memcpy(code, made->code, at);
  memcpy(code + at, part.code, part.size);
  memcpy(code + at + part.size, made->code + at + own, made->size - at - own);
  const uint32_t more = part.size - own;
  for (uint32_t b = 0; b <= made->blocks; b++)
    block[b] = made->block[b] + (b ? more : 0);
  for (uint32_t k = 0; k < made->nlinks; k++) {
    links[k] = made->links[k];
    links[k].at += more;
  }
  part.say.at = at;
  part.say.before = 0;
  Claim claim = *made;
  claim.code = code;
  claim.size += more;
  claim.block = block;
  claim.links = links;
  claim.widened = &part.say;
  claim.nwidened = 1;
  const IR *p = context;
  Layout layout;
  layout_all(p, &layout);
  Witness *w = witness_open(p, &layout);
  REQUIRE(w);
  accepted = witness_function(w, 0, &claim);
  snprintf(refusal, sizeof refusal, "%s", witness_reason(w));
  witness_close(w);
}
#endif
