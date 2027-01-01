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
static unsigned forge_kind;
static void forge_claim(void *context, unsigned k, Claim *c) {
  static unsigned char patched[65536];
  (void)context;
  if (k || !c->nwidened || c->size > sizeof patched)
    return;
  memcpy(patched, c->code, c->size);
  const uint32_t at = c->widened[0].at;
  uint32_t off = at;
  /* Find `cmp rax, 16` (48 83 f8 10) inside the prologue. */
  while (off + 4 < c->size &&
         memcmp(patched + off, "\x48\x83\xf8\x10", 4) != 0)
    off++;
  REQUIRE(off + 4 < c->size);
  if (forge_kind == 0)
    patched[off + 3] = 15; /* cmp rax, 15 */
  else if (forge_kind == 1)
    patched[off - 8] = 0x77; /* jbe -> ja */
  else if (forge_kind == 2)
    patched[off + 6] += 4; /* wrong skip_overlap target */
  else if (forge_kind == 3) {
    /* Break exit_src target in the loop epilogue. */
    uint32_t e = off + 10;
    while (e + 6 < c->size && !(patched[e] == 0x0f && patched[e + 1] == 0x87))
      e++;
    REQUIRE(e + 6 < c->size);
    patched[e + 2] += 1;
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
  for (unsigned kind = 0; kind < 4; kind++) {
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
int main(void) {
  const Target *t = find_target("x86_64-linux");
  REQUIRE(t);
  test_differential(t);
#if RUNS_NATIVE
  test_overlap_runtime(t);
#endif
  test_forgeries(t);
  puts("wide_two: ok");
  return 0;
}
