/* Conformance, differential, overlap and forgery tests for two-slice wide byte
   loops (native/x64/wide_two.c and check/wide_two.c) and std::text::find_bytes
   adaptive pair rotation. */
#include "../differential/run.h"
#include "backend/native/native.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char *current_source = "";
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s\n%s\n", __LINE__, #x,                \
              current_source);                                                 \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
#include "graft.h"
static Program *compile_src(const char *src) {
  current_source = src;
  Error e;
  Program *p = compile((const unsigned char *)src, strlen(src), &e);
  if (!p)
    fprintf(stderr, "E%03u %u..%u %s\n%s\n", e.code, e.at.start, e.at.end,
            e.message, src);
  REQUIRE(p);
  return p;
}
static unsigned seen_wide, seen_two;
static Widened last_said;
static void observe_wide(void *context, unsigned k, Claim *c) {
  (void)context;
  if (!k) {
    seen_wide = c->nwidened;
    if (c->nwidened) {
      last_said = *c->widened;
      seen_two = (last_said.dst_base || last_said.dst_length) ? 1 : 0;
    } else
      seen_two = 0;
  }
}
static uint64_t run_both(const char *src, const Target *t, bool want_trap,
                         bool expect_two_wide) {
  Program *p = compile_src(src);
  Error e;
  Object o;
  Observer obs = {.claimed = observe_wide};
  seen_wide = seen_two = 0;
  REQUIRE(emit_observed(p, t, &o, &e, &obs));
  REQUIRE(!obs.repeated);
  if (expect_two_wide)
    REQUIRE(seen_wide == 1 && seen_two == 1);
  else
    REQUIRE(seen_two == 0);
  uint64_t ir_val = 0;
  Error ir_err = {0};
  const bool ir_fine = evaluate(p, &ir_val, &ir_err);
  if (want_trap)
    REQUIRE(!ir_fine);
  else
    REQUIRE(ir_fine);
#if RUNS_NATIVE
  Loaded l = {0};
  REQUIRE(run_load(&l, &o, NULL, 0));
  const uint64_t args[8] = {0};
  const Outcome out = run_call(&l, l.entry[l.functions - 1], args);
  REQUIRE(!out.broken);
  if (want_trap) {
    REQUIRE(out.trapped);
    REQUIRE(out.code == ir_err.code);
    REQUIRE(out.start == ir_err.at.start);
    REQUIRE(out.end == ir_err.at.end);
  } else {
    REQUIRE(!out.trapped);
    REQUIRE(out.value == ir_val);
  }
  munmap(l.text, l.room);
#endif
  free_object(&o);
  release(p);
  return ir_val;
}
#if RUNS_NATIVE
/* Direct overlap verification against a C model by calling the emitted work
   function with overlapping pointers inside one buffer. */
static void test_overlap_runtime(const Target *t) {
  const char *src =
      "fn work(d: mut u8[], s: u8[]) -> u64 {\n"
      "  let mut i = 0\n"
      "  while i < len(s) {\n"
      "    let c = s[i]\n"
      "    if c >= 97u8 && c <= 122u8 { d[i] = c - 32u8 }\n"
      "    else if c >= 65u8 && c <= 90u8 { d[i] = c + 32u8 }\n"
      "    else { d[i] = c }\n"
      "    i = i + 1\n"
      "  }\n"
      "  i\n"
      "}\n"
      "fn main() -> u64 { 0 }\n";
  Program *p = compile_src(src);
  Error e;
  Object o;
  Observer obs = {.claimed = observe_wide};
  seen_wide = seen_two = 0;
  REQUIRE(emit_observed(p, t, &o, &e, &obs));
  REQUIRE(!obs.repeated && seen_wide == 1 && seen_two == 1);
  Loaded l = {0};
  REQUIRE(run_load(&l, &o, NULL, 0));
  static const int offsets[] = {-32, -17, -16, -15, -7, -1, 0,
                                1,   7,   15,  16,  17, 32};
  for (size_t oi = 0; oi < sizeof offsets / sizeof *offsets; oi++) {
    const int d_off = offsets[oi];
    const uint64_t n = 100;
    unsigned char got[256], want[256];
    for (unsigned k = 0; k < sizeof got; k++)
      got[k] = want[k] = (unsigned char)(32 + (k * 19 + 7) % 95);
    const unsigned base = 64;
    unsigned char *src_g = got + base, *dst_g = got + base + d_off;
    unsigned char *src_w = want + base, *dst_w = want + base + d_off;
    for (uint64_t i = 0; i < n; i++) {
      unsigned char c = src_w[i];
      dst_w[i] = (c >= 'a' && c <= 'z')   ? (unsigned char)(c - 32)
                 : (c >= 'A' && c <= 'Z') ? (unsigned char)(c + 32)
                                          : c;
    }
    const uint64_t args[8] = {(uintptr_t)dst_g, n, (uintptr_t)src_g, n};
    const Outcome out = run_call(&l, l.entry[0], args);
    REQUIRE(!out.broken && !out.trapped && out.value == n);
    REQUIRE(!memcmp(got, want, sizeof got));
  }
  munmap(l.text, l.room);
  free_object(&o);
  release(p);
}
/* A turn that writes before it reads sees its own byte if both addresses are
   equal. No program of Erydan can lend them so, but the code must still do what
   the loop does, byte by byte. */
static void test_store_before_read(const Target *t) {
  const char *src = "fn work(d: mut u8[], s: u8[]) -> u64 {\n"
                    "  let mut sum = 0\n let mut i = 0\n"
                    "  while i < len(s) {\n"
                    "    d[i] = 3u8\n sum = sum + cast(u64, s[i])\n i = i + 1\n"
                    "  }\n"
                    "  sum\n"
                    "}\n"
                    "fn main() -> u64 { 0 }\n";
  Program *p = compile_src(src);
  Error e;
  Object o;
  Observer obs = {.claimed = observe_wide};
  seen_wide = seen_two = 0;
  REQUIRE(emit_observed(p, t, &o, &e, &obs));
  REQUIRE(!obs.repeated && seen_wide == 1 && seen_two == 1);
  Loaded l = {0};
  REQUIRE(run_load(&l, &o, NULL, 0));
  static const int offsets[] = {-16, -1, 0, 1, 15, 16};
  for (size_t k = 0; k < sizeof offsets / sizeof *offsets; k++) {
    const uint64_t n = 100;
    unsigned char got[256], want[256];
    uint64_t sum = 0;
    for (unsigned at = 0; at < sizeof got; at++)
      got[at] = want[at] = (unsigned char)(at * 19 + 7);
    for (uint64_t i = 0; i < n; i++) {
      want[64 + offsets[k] + (int)i] = 3;
      sum += want[64 + i];
    }
    const uint64_t args[8] = {(uintptr_t)(got + 64 + offsets[k]), n,
                              (uintptr_t)(got + 64), n};
    const Outcome out = run_call(&l, l.entry[0], args);
    REQUIRE(!out.broken && !out.trapped && out.value == sum);
    REQUIRE(!memcmp(got, want, sizeof got));
  }
  munmap(l.text, l.room);
  free_object(&o);
  release(p);
}
#endif
static void test_differential(const Target *t) {
  static const struct {
    bool two_wide;
    bool want_trap;
    const char *src;
  } cases[] = {
      /* Pure copy, while i < len(src) */
      {true, false,
       "fn work(d: mut u8[], s: u8[]) -> u64 {\n"
       "  let mut i = 0\n"
       "  while i < len(s) { d[i] = s[i]\n i = i + 1 }\n"
       "  i\n"
       "}\n"
       "fn main() -> u64 {\n"
       "  let mut a = own(u8, 129)\n let mut b = own(u8, 129)\n"
       "  let mut k = 0\n"
       "  while k < len(a) { a[k] = cast(u8, (k * 37 + 11) % 256)\n k = k + 1 }\n"
       "  let mut h = 0\n"
       "  let lens = [0,1,15,16,17,31,32,33,47,48,49,64,129]\n"
       "  let mut li = 0\n"
       "  while li < len(lens) {\n"
       "    let n = lens[li]\n"
       "    let _ = work(b[..n], a[..n])\n"
       "    let mut j = 0\n"
       "    while j < n { h = (h * 131 + cast(u64, b[j])) % 1000000007\n j = j + 1 }\n"
       "    li = li + 1\n"
       "  }\n"
       "  h\n"
       "}\n"},
      /* Pure copy, while i < len(dst) */
      {true, false,
       "fn work(d: mut u8[], s: u8[]) -> u64 {\n"
       "  let mut i = 0\n"
       "  while i < len(d) { d[i] = s[i]\n i = i + 1 }\n"
       "  i\n"
       "}\n"
       "fn main() -> u64 {\n"
       "  let mut a = own(u8, 129)\n let mut b = own(u8, 129)\n"
       "  let mut k = 0\n"
       "  while k < len(a) { a[k] = cast(u8, (k * 29 + 5) % 256)\n k = k + 1 }\n"
       "  let mut h = 0\n"
       "  let lens = [0,1,15,16,17,31,32,33,64,129]\n"
       "  let mut li = 0\n"
       "  while li < len(lens) {\n"
       "    let n = lens[li]\n"
       "    let _ = work(b[..n], a[..n])\n"
       "    let mut j = 0\n"
       "    while j < n { h = (h * 131 + cast(u64, b[j])) % 1000000007\n j = j + 1 }\n"
       "    li = li + 1\n"
       "  }\n"
       "  h\n"
       "}\n"},
      /* Case toggle + sum */
      {true, false,
       "fn work(d: mut u8[], s: u8[]) -> u64 {\n"
       "  let mut sum = 0\n let mut i = 0\n"
       "  while i < len(s) {\n"
       "    let c = s[i]\n"
       "    if c >= 97u8 && c <= 122u8 { d[i] = c - 32u8 }\n"
       "    else if c >= 65u8 && c <= 90u8 { d[i] = c + 32u8 }\n"
       "    else { d[i] = c }\n"
       "    sum = sum + cast(u64, c)\n i = i + 1\n"
       "  }\n"
       "  sum\n"
       "}\n"
       "fn main() -> u64 {\n"
       "  let mut a = own(u8, 129)\n let mut b = own(u8, 129)\n"
       "  let mut k = 0\n"
       "  while k < len(a) { a[k] = cast(u8, 32 + k % 95)\n k = k + 1 }\n"
       "  let mut h = 0\n"
       "  let lens = [0,1,15,16,17,31,32,33,64,129]\n"
       "  let mut li = 0\n"
       "  while li < len(lens) {\n"
       "    let n = lens[li]\n"
       "    h = (h + work(b[..n], a[..n])) % 1000000007\n"
       "    let mut j = 0\n"
       "    while j < n { h = (h * 31 + cast(u64, b[j])) % 1000000007\n j = j + 1 }\n"
       "    li = li + 1\n"
       "  }\n"
       "  h\n"
       "}\n"},
      /* Wrapping add + reversed sub + 2 sums */
      {true, false,
       "fn work(d: mut u8[], s: u8[]) -> u64 {\n"
       "  let mut s1 = 0\n let mut s2 = 0\n let mut i = 0\n"
       "  while i < len(s) {\n"
       "    let c = s[i]\n"
       "    if c >= 48u8 && c <= 57u8 {\n"
       "      d[i] = 57u8 - c\n s1 = s1 + cast(u64, c - 48u8)\n"
       "    } else {\n"
       "      d[i] = wrapping_add(c, 3u8)\n s2 = s2 + 1\n"
       "    }\n"
       "    i = i + 1\n"
       "  }\n"
       "  s1 * 1000 + s2\n"
       "}\n"
       "fn main() -> u64 {\n"
       "  let mut a = own(u8, 100)\n let mut b = own(u8, 100)\n"
       "  let mut k = 0\n"
       "  while k < len(a) { a[k] = cast(u8, (k * 17) % 256)\n k = k + 1 }\n"
       "  let r = work(b[..], a[..])\n"
       "  let mut h = r\n let mut j = 0\n"
       "  while j < len(b) { h = (h * 131 + cast(u64, b[j])) % 1000000007\n j = j + 1 }\n"
       "  h\n"
       "}\n"},
      /* Sum near 2^55 boundary (both below and at/above) */
      {true, false,
       "fn work(d: mut u8[], s: u8[], start: u64) -> u64 {\n"
       "  let mut sum = start\n let mut i = 0\n"
       "  while i < len(s) {\n"
       "    let c = s[i]\n d[i] = c\n sum = sum + cast(u64, c)\n i = i + 1\n"
       "  }\n"
       "  sum\n"
       "}\n"
       "fn main() -> u64 {\n"
       "  let mut a = own(u8, 40)\n let mut b = own(u8, 40)\n"
       "  let mut k = 0\n"
       "  while k < len(a) { a[k] = cast(u8, k + 1)\n k = k + 1 }\n"
       "  let lim = 1 << 55\n"
       "  let x = work(b[..], a[..], lim - 1)\n"
       "  let y = work(b[..], a[..], lim)\n"
       "  (x - (lim - 1)) * 10000 + (y - lim)\n"
       "}\n"},
      /* Conditional write must NOT be widened (must preserve dst on c == 0) */
      {false, false,
       "fn work(d: mut u8[], s: u8[]) -> u64 {\n"
       "  let mut i = 0\n"
       "  while i < len(s) {\n"
       "    let c = s[i]\n"
       "    if c != 0u8 { d[i] = c }\n"
       "    i = i + 1\n"
       "  }\n"
       "  i\n"
       "}\n"
       "fn main() -> u64 {\n"
       "  let mut a = own(u8, 48)\n let mut b = own(u8, 48)\n"
       "  let mut k = 0\n"
       "  while k < len(a) {\n"
       "    b[k] = 77u8\n"
       "    if k % 3 == 0 { a[k] = 0u8 } else { a[k] = cast(u8, k + 1) }\n"
       "    k = k + 1\n"
       "  }\n"
       "  let _ = work(b[..], a[..])\n"
       "  let mut h = 0\n k = 0\n"
       "  while k < len(b) { h = (h * 131 + cast(u64, b[k])) % 1000000007\n k = k + 1 }\n"
       "  h\n"
       "}\n"},
      /* Unequal lengths (dst > src with while i < len(src)) */
      {true, false,
       "fn work(d: mut u8[], s: u8[]) -> u64 {\n"
       "  let mut i = 0\n"
       "  while i < len(s) { d[i] = s[i]\n i = i + 1 }\n"
       "  i\n"
       "}\n"
       "fn main() -> u64 {\n"
       "  let mut a = own(u8, 50)\n let mut b = own(u8, 80)\n"
       "  let mut k = 0\n"
       "  while k < len(a) { a[k] = cast(u8, k + 3)\n k = k + 1 }\n"
       "  b[50] = 99u8\n"
       "  let _ = work(b[..], a[..])\n"
       "  cast(u64, b[49]) * 1000 + cast(u64, b[50])\n"
       "}\n"},
      /* Trap: dst shorter than src */
      {true, true,
       "fn work(d: mut u8[], s: u8[]) -> u64 {\n"
       "  let mut i = 0\n"
       "  while i < len(s) { d[i] = s[i]\n i = i + 1 }\n"
       "  i\n"
       "}\n"
       "fn main() -> u64 {\n"
       "  let mut a = own(u8, 64)\n let mut b = own(u8, 37)\n"
       "  work(b[..], a[..])\n"
       "}\n"},
      /* Trap: src shorter than dst with while i < len(dst) */
      {true, true,
       "fn work(d: mut u8[], s: u8[]) -> u64 {\n"
       "  let mut i = 0\n"
       "  while i < len(d) { d[i] = s[i]\n i = i + 1 }\n"
       "  i\n"
       "}\n"
       "fn main() -> u64 {\n"
       "  let mut a = own(u8, 33)\n let mut b = own(u8, 64)\n"
       "  work(b[..], a[..])\n"
       "}\n"},
  };
  for (size_t k = 0; k < sizeof cases / sizeof *cases; k++)
    (void)run_both(cases[k].src, t, cases[k].want_trap, cases[k].two_wide);
  /* std::text::find_bytes edge cases with adaptive pair rotation */
  const char *find_src =
      "import std::text\n"
      "fn check(h: u8[], n: u8[], from: u64, want_ok: bool, want_at: u64) -> u64 {\n"
      "  let f = text::find_bytes(h, n, from)\n"
      "  if f.ok { if !want_ok { return 1000 } if f.index != want_at { return 1000 } }\n"
      "  else { if want_ok { return 1000 } }\n"
      "  1\n"
      "}\n"
      "fn main() -> u64 {\n"
      "  let mut sum = 0\n"
      "  sum = sum + check(b\"worker user error\", b\"error\", 0, true, 12)\n"
      "  sum = sum + check(b\"error\", b\"error\", 0, true, 0)\n"
      "  sum = sum + check(b\"rrerror\", b\"error\", 0, true, 2)\n"
      "  sum = sum + check(b\"xerrrerror\", b\"error\", 1, true, 5)\n"
      "  sum = sum + check(b\"worker user\", b\"error\", 0, false, 0)\n"
      "  sum = sum + check(b\"baaa\", b\"aaa\", 0, true, 1)\n"
      "  sum = sum + check(b\"cbbb\", b\"abbb\", 0, false, 0)\n"
      "  sum = sum + check(b\"abc\", b\"\", 2, true, 2)\n"
      "  sum = sum + check(b\"abc\", b\"abcd\", 0, false, 0)\n"
      "  sum = sum + check(b\"abc\", b\"c\", 0, true, 2)\n"
      "  sum = sum + check(b\"abc\", b\"bc\", 0, true, 1)\n"
      "  sum = sum + check(b\"abc\", b\"abc\", 1, false, 0)\n"
      "  sum\n"
      "}\n";
  REQUIRE(run_both(find_src, t, false, false) == 12);
}
/* One way each in which code could be wrong: what it changes, and how. */
enum {
  NEAR_CHUNKS,   /* cmp rax, 16 -> 15 */
  TURNED_ORDER,  /* jb -> ja */
  EQUAL_ADDRESS, /* jb -> jbe, which lets equal addresses in */
  LEFT_OVERLAP,
  LEFT_SOURCE,
  LEFT_TARGET,
  LEFT_ROUNDS,
  FORGERIES
};
static unsigned forge_kind;
/* The n-th `ja rel32` from `at`, counted from 0. */
static uint32_t ja_after(const unsigned char *code, uint32_t size, uint32_t at,
                         unsigned n) {
  for (; at + 6 <= size; at++)
    if (code[at] == 0x0f && code[at + 1] == 0x87) {
      if (!n--)
        return at;
      at += 5;
    }
  REQUIRE(at + 6 <= size); /* there is no such branch */
  return 0;
}
static void forge_claim(void *context, unsigned k, Claim *c) {
  static unsigned char patched[65536];
  (void)context;
  if (k || !c->nwidened)
    return;
  REQUIRE(c->size <= sizeof patched);
  memcpy(patched, c->code, c->size);
  uint32_t off = c->widened[0].at;
  /* Find `cmp rax, 16` (48 83 f8 10) inside the prologue. */
  while (off + 4 < c->size &&
         memcmp(patched + off, "\x48\x83\xf8\x10", 4) != 0)
    off++;
  REQUIRE(off + 10 < c->size && patched[off - 8] == 0x72);
  switch (forge_kind) {
  case NEAR_CHUNKS:
    patched[off + 3] = 15;
    break;
  case TURNED_ORDER:
    patched[off - 8] = 0x77;
    break;
  case EQUAL_ADDRESS:
    patched[off - 8] = 0x76;
    break;
  case LEFT_OVERLAP:
    patched[off + 6] += 4;
    break;
  default: {
    /* Two guards of the lengths come first, then the way out of the rounds,
       which follows `add counter, 16; lea rax, [counter + 16]`. */
    const unsigned n = forge_kind - LEFT_SOURCE;
    const uint32_t at = ja_after(patched, c->size, off + 10, n);
    const uint32_t round = ja_after(patched, c->size, off + 10, 2);
    REQUIRE(at <= round && patched[round + 9] == 0x0f &&
            patched[round + 10] == 0x86); /* cmp rax, dst_len; jbe again */
    patched[at + 2] += 1;
  }
  }
  c->code = patched;
}
static void test_forgeries(const Target *t) {
  const char *src =
      "fn work(d: mut u8[], s: u8[]) -> u64 {\n"
      "  let mut sum = 0\n let mut i = 0\n"
      "  while i < len(s) {\n"
      "    let c = s[i]\n d[i] = c\n sum = sum + cast(u64, c)\n i = i + 1\n"
      "  }\n"
      "  sum\n"
      "}\n"
      "fn main() -> u64 { 0 }\n";
  Program *p = compile_src(src);
  for (unsigned kind = 0; kind < FORGERIES; kind++) {
    forge_kind = kind;
    Object o;
    Error e;
    Observer obs = {.claimed = forge_claim};
    /* Witness must refuse the forged claim and re-emit scalar (repeated == 1). */
    REQUIRE(emit_observed(p, t, &o, &e, &obs));
    REQUIRE(obs.repeated == 1);
    free_object(&o);
  }
  release(p);
}
static Program *loop_of(const char *turn) {
  static char text[512];
  snprintf(text, sizeof text,
           "fn work(d: mut u8[], s: u8[]) -> u64 {\n"
           "  let mut sum = 0\n let mut i = 0\n"
           "  while i < len(s) {\n    let c = s[i]\n    %s\n    i = i + 1\n  }\n"
           "  sum\n"
           "}\n"
           "fn main() -> u64 { 0 }\n",
           turn);
  return compile_src(text);
}
static void emit_with(const char *turn, const Target *t,
                      void (*with)(void *, unsigned, Claim *)) {
  Program *p = loop_of(turn);
  Error e;
  Object o;
  Observer obs = {.context = &p->ir, .claimed = with};
  REQUIRE(emit_observed(p, t, &o, &e, &obs));
  free_object(&o);
  release(p);
}
/* The right code of one loop before another that does something else. */
static void test_grafts(const Target *t) {
  static const char more[] = "a turn of a two-slice wide loop asks for more",
                    bytes[] = "a two-slice wide loop writes other bytes",
                    adds[] = "a wide loop adds something else";
  static const struct {
    const char *is, *other, *why;
  } pairs[] = {
      /* A byte of the target that the loop leaves as it was. Not that for 0,
         which comes first, since no target is known before a write. */
      {"sum = sum + 1 if c != 200u8 { d[i] = c } else { d[i] = 0u8 }",
       "sum = sum + 1 if c != 200u8 { d[i] = c }", more},
      {"sum = sum + 1 d[i] = 7u8", "sum = sum + 1 d[i] = 8u8", bytes},
      {"sum = sum + 1 d[i] = 7u8", "sum = sum + 2 d[i] = 7u8", adds},
      {"sum = sum + 1 d[i] = 7u8", "sum = sum + 1 d[i] = 7u8 i = i + 1", more},
      {"sum = sum + 1 d[i] = c", "sum = sum + 1 d[i] = wrapping_add(c, 1u8)", bytes},
  };
  for (size_t k = 0; k < sizeof pairs / sizeof *pairs; k++) {
    emit_with(pairs[k].is, t, cut);
    REQUIRE(part.say.dst_base);
    emit_with(pairs[k].is, t, graft);
    REQUIRE(accepted);
    emit_with(pairs[k].other, t, graft);
    REQUIRE(!accepted && !strcmp(refusal, pairs[k].why));
  }
}
int main(void) {
  const Target *t = find_target("x86_64-linux");
  REQUIRE(t);
  test_differential(t);
#if RUNS_NATIVE
  test_overlap_runtime(t);
  test_store_before_read(t);
#endif
  test_forgeries(t);
  test_grafts(t);
  puts("wide_two: ok");
  return 0;
}
