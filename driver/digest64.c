/* SHA-512 and BLAKE2b are tooling/erydan/digest64.ery with its modules sha512
   and blake2b. The build makes machine code of them, or C on a host without
   native libraries. Here is what feeds them. */
#include "digest64.h"
#ifdef ERYDAN_NATIVE_PARTS
#include "digest64_part.h"
#include "part.h"
static void erydan_sha512_start(uint64_t *s, size_t n) {
  ran(ery_sha512_start(s, n));
}
static void erydan_sha512_blocks(uint64_t *s, size_t n, const uint8_t *bytes,
                                 size_t count) {
  ran(ery_sha512_blocks(s, n, bytes, count));
}
static void erydan_sha512_end(uint64_t *s, size_t n, const uint8_t *tail,
                              size_t count, uint64_t total, uint8_t *out,
                              size_t room) {
  ran(ery_sha512_end(s, n, tail, count, total, out, room));
}
static void erydan_blake2b_start(uint64_t *s, size_t n) {
  ran(ery_blake2b_start(s, n));
}
static void erydan_blake2b_blocks(uint64_t *s, size_t n, const uint8_t *bytes,
                                  size_t count, uint64_t before) {
  ran(ery_blake2b_blocks(s, n, bytes, count, before));
}
static void erydan_blake2b_end(uint64_t *s, size_t n, const uint8_t *tail,
                               size_t count, uint64_t total, uint8_t *out,
                               size_t room) {
  ran(ery_blake2b_end(s, n, tail, count, total, out, room));
}
#else
#include "digest64_part.c"
#endif
enum { WORDS = 8, BLOCK = 128, OUT = 64 };
enum { PIECE = 1 << 20 }; /* the most elements that an entry takes */
static size_t piece(size_t left) {
  return left < PIECE ? left / BLOCK * BLOCK : PIECE;
}
void sha512(const uint8_t *bytes, size_t n, uint8_t out[64]) {
  uint64_t state[WORDS];
  erydan_sha512_start(state, WORDS);
  size_t at = 0;
  while (n - at >= BLOCK) {
    const size_t take = piece(n - at);
    erydan_sha512_blocks(state, WORDS, bytes + at, take);
    at += take;
  }
  erydan_sha512_end(state, WORDS, bytes + at, n - at, n, out, OUT);
}
void blake2b(const uint8_t *bytes, size_t n, uint8_t out[64]) {
  uint64_t state[WORDS];
  erydan_blake2b_start(state, WORDS);
  size_t at = 0;
  while (n - at > BLOCK) { /* the last block is the end's, also a whole one */
    const size_t take = piece(n - at - 1);
    erydan_blake2b_blocks(state, WORDS, bytes + at, take, at);
    at += take;
  }
  erydan_blake2b_end(state, WORDS, bytes + at, n - at, n, out, OUT);
}
