/* Values of 32 bits in instructions of 32 bits: ror for a rotation that EryIR
   puts together from two shifts, and sums, differences and complements that
   wrap. For every distance: that there is one ror where there may be one and
   none where there may not, and what the code gives beside the interpreter and
   an account written here. Then code that is wrong: every change of one byte,
   a ror of a value that may have more than 32 bits, and a frame that is taken
   in 32 bits. Code runs only on Linux and macOS on x86-64. */
#include "../differential/run.h"
#include "../ir_tables.h"
#include "backend/check/decode.h"
#include "backend/native/native.h"
#include "once.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
static char now[512];
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s\n%s\n", __LINE__, #x, now);          \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
static Program *build(const char *go, uint32_t k) {
  const int n = snprintf(now, sizeof now,
                         "%s fn main()->u64{cast(u64,go(%" PRIu32 "%s))}", go,
                         k, strstr(go, "(x:u64)") ? "" : "u32");
  REQUIRE(n > 0 && (size_t)n < sizeof now);
  Error e;
  Program *p = compile((const unsigned char *)now, (size_t)n, &e);
  if (!p)
    fprintf(stderr, "E%u at %u: %s\n", e.code, e.at.start, e.message);
  REQUIRE(p);
  return p;
}
static unsigned rors, halves;
static unsigned long judged, calls;
/* The function before main, and what of its code this is about. */
static void look(void *context, unsigned k, Claim *c) {
  if (k + 2 != ((const Program *)context)->ir.nf)
    return;
  rors = halves = 0;
  for (size_t at = 0; at < c->size;) {
    Decoded d;
    const unsigned n = decode(c->code + at, c->size - at, &d);
    REQUIRE(n);
    rors += d.op == D_ROR;
    halves += d.half;
    at += n;
  }
}
static const uint32_t values[] = {
    0,          1,          2,          3,          63,         64,
    0x7fffffff, 0x80000000, 0x80000001, 0xffffffff, 0xfffffffe, 0x12345678,
    0xdeadbeef, 0x00010000, 0xffff0000, 0x55555555};
/* Compares a function of one u32 with what is expected of it. */
static void agrees(const char *go, unsigned most_rors, unsigned least_halves,
                   uint32_t (*expected)(uint32_t, unsigned), unsigned r) {
  Program *p = build(go, 0);
  Observer o = {.context = p, .claimed = look};
  Object object;
  Error e;
  REQUIRE(emit_observed(p, find_target("x86_64-linux"), &object, &e, &o));
  REQUIRE(!o.repeated && rors == most_rors && halves >= least_halves);
#if RUNS_NATIVE
  static Loaded loaded;
  REQUIRE(run_load(&loaded, &object, NULL, 0));
#endif
  for (unsigned k = 0; k < sizeof values / sizeof *values; k++) {
    const uint32_t x = values[k];
    uint64_t value;
    Program *q = build(go, x);
    REQUIRE(evaluate(q, &value, &e) && value == expected(x, r));
    release(q);
#if RUNS_NATIVE
    const Outcome out =
        run_call(&loaded, loaded.entry[p->ir.nf - 2], (const uint64_t[8]){x});
    REQUIRE(!out.trapped && !out.broken && out.value == value);
#endif
    calls++;
  }
  free_object(&object);
  release(p);
}
static uint32_t right(uint32_t x, unsigned r) { return x >> r | x << (32 - r); }
static uint32_t right_plus(uint32_t x, unsigned r) {
  return right(x, r) + (x >> r);
}
/* What a wrong mask leaves out of the upper part. */
static uint32_t less(uint32_t x, unsigned r) {
  return x >> r | (x & ((1u << r) - 1) >> 1) << (32 - r);
}
static uint32_t short_by_one(uint32_t x, unsigned r) {
  return x >> r | (x & ((1u << r) - 1)) << (31 - r);
}
static uint32_t short_mul(uint32_t x, unsigned r) {
  return x >> r | x << (31 - r);
}
static uint32_t of_two(uint32_t x, unsigned r) {
  return x >> r | ((x ^ 5) & ((1u << r) - 1)) << (32 - r);
}
static uint32_t excluded(uint32_t x, unsigned r) { return right(x, r); }
static uint32_t wrapped(uint32_t x, unsigned r) {
  return ~(x + (x ^ r) - 77u) - ~x + 0x7ffffff0u;
}
static void rotations(void) {
  char go[256];
  for (unsigned r = 1; r < 32; r++) {
    const uint32_t mask = (1u << r) - 1;
    /* Both orders of the parts and of the mask. */
    snprintf(go, sizeof go, "fn go(x:u32)->u32{(x>>%u)|((x&%uu32)<<%u)}", r,
             mask, 32 - r);
    agrees(go, 1, 0, right, r);
    snprintf(go, sizeof go, "fn go(x:u32)->u32{((%uu32&x)<<%u)|(x>>%u)}", mask,
             32 - r, r);
    agrees(go, 1, 0, right, r);
    /* Wrapping multiplication by 2^(32-r) in both orders and via a slot. */
    const uint32_t mul = 1u << (32 - r);
    snprintf(go, sizeof go, "fn go(x:u32)->u32{(x>>%u)|wrapping_mul(x,%uu32)}",
             r, mul);
    agrees(go, 1, 0, right, r);
    snprintf(go, sizeof go, "fn go(x:u32)->u32{wrapping_mul(%uu32,x)|(x>>%u)}",
             mul, r);
    agrees(go, 1, 0, right, r);
    snprintf(
        go, sizeof go,
        "fn go(k:u32)->u32{let mut x=k let y=(x>>%u)|wrapping_mul(x,%uu32) "
        "x=0u32 x^y}",
        r, mul);
    agrees(go, 1, 0, right, r);
    snprintf(go, sizeof go, "fn go(x:u32)->u32{(x>>%u)|wrapping_mul(x,%uu32)}",
             r, mul >> 1);
    agrees(go, 0, 0, short_mul, r);
    snprintf(go, sizeof go,
             "fn go(x:u32)->u32{let y=x^5u32 (x>>%u)|wrapping_mul(y,%uu32)}", r,
             mul);
    agrees(go, 0, 0, of_two, r);
    /* Through a slot whose value changes afterwards. */
    snprintf(go, sizeof go,
             "fn go(k:u32)->u32{let mut x=k let y=(x>>%u)|((x&%uu32)<<%u) "
             "x=0u32 x^y}",
             r, mask, 32 - r);
    agrees(go, 1, 0, right, r);
    /* Not a rotation, or its parts are wanted for something else. */
    snprintf(go, sizeof go, "fn go(x:u32)->u32{(x>>%u)|((x&%uu32)<<%u)}", r,
             mask >> 1, 32 - r);
    agrees(go, 0, 0, less, r);
    snprintf(go, sizeof go, "fn go(x:u32)->u32{(x>>%u)|((x&%uu32)<<%u)}", r,
             mask, 31 - r);
    agrees(go, 0, 0, short_by_one, r);
    snprintf(go, sizeof go,
             "fn go(x:u32)->u32{let y=x^5u32 (x>>%u)|((y&%uu32)<<%u)}", r, mask,
             32 - r);
    agrees(go, 0, 0, of_two, r);
    snprintf(go, sizeof go, "fn go(x:u32)->u32{(x>>%u)^((x&%uu32)<<%u)}", r,
             mask, 32 - r);
    agrees(go, 0, 0, excluded, r);
    snprintf(go, sizeof go,
             "fn go(x:u32)->u32{let l=x>>%u "
             "wrapping_add(l|((x&%uu32)<<%u),l)}",
             r, mask, 32 - r);
    agrees(go, 0, 1, right_plus, r);
  }
  for (unsigned r = 1; r < 8; r++) {
    snprintf(go, sizeof go,
             "fn go(x:u32)->u32{wrapping_add(wrapping_sub(~wrapping_sub("
             "wrapping_add(x,x^%uu32),77u32),~x),2147483632u32)}",
             r);
    agrees(go, 0, 6, wrapped, r);
  }
}
/* Code of the function before main, changed, against the EryIR of a program. */
typedef struct {
  const Program *made, *told;
  void (*change)(Witness *, unsigned, Claim *, unsigned char *);
  bool done;
} Forgery;
static void forge(void *context, unsigned k, Claim *c) {
  Forgery *f = context;
  if (k + 2 != f->made->ir.nf)
    return;
  static unsigned char code[4096];
  REQUIRE(c->size <= sizeof code);
  memcpy(code, c->code, c->size);
  Layout layout;
  layout_all(&f->told->ir, &layout);
  Witness *w = witness_open(&f->told->ir, &layout);
  REQUIRE(w);
  Claim claim = *c;
  claim.code = code;
  f->change(w, k, &claim, code);
  witness_close(w);
  f->done = true;
}
static void forges(const char *made, const char *told,
                   void (*change)(Witness *, unsigned, Claim *,
                                  unsigned char *)) {
  Program *p = build(made, 0), *q = build(told, 0);
  Forgery f = {p, q, change, false};
  Observer o = {.context = &f, .claimed = forge};
  Object object;
  Error e;
  REQUIRE(emit_observed(p, find_target("x86_64-linux"), &object, &e, &o));
  REQUIRE(f.done && !o.repeated);
  free_object(&object);
  release(p);
  release(q);
}
static void bytes(Witness *w, unsigned k, Claim *c, unsigned char *code) {
  REQUIRE(witness_function(w, k, c));
  for (uint32_t at = 0; at < c->size; at++)
    for (unsigned by = 1; by < 256; by++) {
      code[at] = (unsigned char)(code[at] + by);
      const bool accepted = witness_function(w, k, c);
      if (accepted)
        fprintf(stderr, "byte %u of %u is %02x now\n", at, c->size, code[at]);
      REQUIRE(!accepted);
      code[at] = (unsigned char)(code[at] - by);
      judged++;
    }
}
/* The product is the same number as the shift, and the same check is not made,
   but the value has 64 bits. */
static void longer(Witness *w, unsigned k, Claim *c, unsigned char *code) {
  (void)code;
  static unsigned char omit[OPS];
  unsigned left = 0;
  for (unsigned n = 0; n < 32 && !left; n++)
    if (c->omit[n] == OMIT_SECOND) {
      omit[n] = OMIT_FIRST;
      left++;
    }
  REQUIRE(left == 1);
  c->omit = omit;
  REQUIRE(!witness_function(w, k, c));
  REQUIRE(!strcmp(witness_reason(w),
                  "bits are turned of what may have more than 32"));
  judged++;
}
/* sub rsp and add rsp without their prefix are sub esp and add esp. */
static void frame(Witness *w, unsigned k, Claim *c, unsigned char *code) {
  static uint32_t block[OPS];
  static Link links[OPS];
  static const unsigned char down[] = {0x48, 0x83, 0xec},
                             up[] = {0x48, 0x83, 0xc4};
  unsigned found = 0;
  REQUIRE(witness_function(w, k, c));
  const Claim whole = *c;
  static unsigned char all[4096];
  memcpy(all, code, c->size);
  for (uint32_t at = 0; at + 3 < whole.size; at++) {
    if (memcmp(all + at, down, 3) && memcmp(all + at, up, 3))
      continue;
    memcpy(code, all, at);
    memcpy(code + at, all + at + 1, whole.size - at - 1);
    *c = whole;
    c->size--;
    c->block = block;
    c->links = links;
    for (uint32_t n = 0; n <= whole.blocks; n++)
      block[n] = whole.block[n] - (whole.block[n] > at);
    for (uint32_t n = 0; n < whole.nlinks; n++) {
      links[n] = whole.links[n];
      links[n].at -= links[n].at > at;
    }
    REQUIRE(!witness_function(w, k, c));
    found++;
    judged++;
  }
  REQUIRE(found >= 2);
}
int main(void) {
  rotations();
  static const char *const changed[] = {
      "fn go(x:u32)->u32{(x>>7)|((x&127u32)<<25)}",
      "fn go(x:u32)->u32{let y=(x>>7)|((x&127u32)<<25) wrapping_sub(y,x)}",
      "fn go(x:u32)->u32{wrapping_sub(wrapping_add(x,300u32),x>>3)}",
      "fn go(x:u32)->u32{~wrapping_sub(x,9u32)}",
  };
  for (unsigned k = 0; k < sizeof changed / sizeof *changed; k++)
    forges(changed[k], changed[k], bytes);
  forges("fn go(x:u32)->u32{(x>>6)|((x&63)<<26)}",
         "fn go(x:u64)->u64{(x>>6)|((x&63)*67108864)}", longer);
  static const char framed[] =
      "fn go(x:u32)->u32{let a=[x,x,3u32,4u32] a[cast(u64,x)%4]}";
  forges(framed, framed, frame);
  printf("calls: %lu, wrong code refused: %lu\n", calls, judged);
  return 0;
}
