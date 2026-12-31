/* Loops over bytes that go sixteen at a time. For each loop: whether it does,
   and what the code gives beside the interpreter and an account in C, for
   lengths and beginnings around sixteen and for sums around the bounds that
   the code asks for, with the place and the code of a trap. Then code and
   claims that are wrong: every bit of the code of a loop is turned, and the
   witness has to refuse that, or else the code must still do the same. Code
   runs only on Linux and macOS on x86-64. */
#include "../differential/run.h"
#include "backend/native/native.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char *source = "";
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s\n%s\n", __LINE__, #x, source);       \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
/* What a turn does with the byte and with the two sums. */
typedef unsigned char Byte;
typedef Byte Model(Byte c, uint64_t *s, uint64_t *r);
typedef struct {
  bool wide;
  const char *body; /* of the loop, with a, i, s and r */
  Model *model;     /* NULL if only the interpreter says what it does */
} Case;
static Byte swapped(Byte c, uint64_t *s, uint64_t *r) {
  (void)r;
  *s += c;
  return c >= 'a' && c <= 'z' ? (Byte)(c - 32)
         : c >= 'A' && c <= 'Z' ? (Byte)(c + 32)
                                : c;
}
static Byte lines(Byte c, uint64_t *s, uint64_t *r) {
  (void)r;
  *s += c == '\n';
  return c;
}
static Byte classes(Byte c, uint64_t *s, uint64_t *r) {
  *s += c >= '0' && c <= '9';
  *r += c == 0 || c > 200 ? 3 : 0;
  return c;
}
static Byte filled(Byte c, uint64_t *s, uint64_t *r) {
  (void)c;
  (void)s;
  (void)r;
  return 7;
}
static Byte cleared(Byte c, uint64_t *s, uint64_t *r) {
  (void)c;
  *s += 1;
  (void)r;
  return 0;
}
static Byte turned(Byte c, uint64_t *s, uint64_t *r) {
  (void)r;
  *s += (Byte)(c + 200);
  return (Byte)(c ^ 128);
}
static Byte after(Byte c, uint64_t *s, uint64_t *r) {
  c = c > 99 ? 99 : c;
  *s += c;
  *r += 255;
  return c;
}
static Byte held(Byte c, uint64_t *s, uint64_t *r) {
  (void)r;
  *s += c < 128 ? 1 : 2;
  return c < 10 ? (Byte)(c + 48) : c;
}
static const Case cases[] = {
    {true,
     "let c=a[i] if c>=97u8{if c<=122u8{a[i]=c-32u8}}else{if c>=65u8{"
     "if c<=90u8{a[i]=c+32u8}}} s=s+cast(u64,c)",
     swapped},
    {true, "if a[i]==10u8{s=s+1}", lines},
    {true,
     "let c=a[i] if c>=48u8&&c<=57u8{s=s+1} if c==0u8||c>200u8{r=r+3}",
     classes},
    {true, "if a[i]!=7u8{a[i]=7u8}", filled},
    {true, "a[i]=0u8 s=1+s", cleared},
    {true,
     "let c=a[i] s=s+cast(u64,wrapping_add(c,200u8)) a[i]=c^128u8", turned},
    /* What is read again is what was written. */
    {true, "if a[i]>99u8{a[i]=99u8} s=s+cast(u64,a[i]) r=r+255", after},
    /* A variable of the turn alone. */
    {true,
     "let mut d=a[i] let mut m=2 if d<128u8{m=1} s=s+m if d<10u8{d=d+48u8} "
     "a[i]=d",
     held},
    /* Not of one byte: more of the turn before, of the place, or of others. */
    {false, "s=s+cast(u64,a[i]) if s>1000{s=s-1000}", NULL},
    {false, "a[i]=cast(u8,i&127)", NULL},
    {false, "if i+1<len(a){a[i]=a[i+1]}", NULL},
    {false, "if a[i]==10u8{s=i}", NULL},
    {false, "s=s+cast(u64,a[i])+r", NULL},
    {false, "r=s s=s+1", NULL},
    /* More than 255 in a turn, or a turn that can trap or end the loop. */
    {false, "s=s+cast(u64,a[i])*2", NULL},
    {false, "a[i]=a[i]+1u8", NULL},
    {false, "s=s+100/cast(u64,a[i])", NULL},
    {false, "if a[i]==10u8{return s} s=s+1", NULL},
    /* A step of another length, or none for some bytes. */
    {false, "s=s+1 if a[i]==3u8{i=i+1}", NULL},
    /* Too many ranges. */
    {false, "s=s+cast(u64,a[i]%7u8)", NULL}};
static unsigned wide, tried, kept;
static const Program *taken;
static Widened said;
static void look(void *context, unsigned k, Claim *c) {
  (void)context;
  if (!k) {
    wide = c->nwidened;
    REQUIRE(wide <= 1);
    if (wide)
      said = *c->widened;
  }
}
static const uint64_t lengths[] = {0, 1, 15, 16, 17, 31, 32, 33, 47, 48, 300},
                      starts[] = {0, 1, 16, 40, UINT64_MAX - 3},
                      sums[] = {0, (UINT64_C(1) << 55) - 1, UINT64_C(1) << 55,
                                UINT64_MAX - 20};
enum {
  LENGTHS = sizeof lengths / sizeof *lengths,
  STARTS = sizeof starts / sizeof *starts,
  SUMS = sizeof sums / sizeof *sums
};
static Program *build(const Case *c, uint64_t k, uint64_t n, uint64_t from,
                      uint64_t sum) {
  static char text[2048];
  snprintf(text, sizeof text,
           "fn go(k:u64,n:u64,from:u64,sum:u64)->u64{let mut a=own(u8,n) "
           "let mut j=0 while j<n{a[j]=cast(u8,(j*167+k*59)%%256) j=j+1} "
           "let mut s=sum let mut r=5 let mut i=from "
           "while i<len(a){%s i=i+1} let mut t=wrapping_mul(s,3) "
           "t=wrapping_add(wrapping_mul(t,31),r) "
           "t=wrapping_add(wrapping_mul(t,31),i) j=0 "
           "while j<n{t=wrapping_add(wrapping_mul(t,31),cast(u64,a[j])) "
           "j=j+1} t}fn main()->u64{go(%" PRIu64 ",%" PRIu64 ",%" PRIu64
           ",%" PRIu64 ")}",
           c->body, k, n, from, sum);
  source = text;
  Error e;
  Program *p = compile((const unsigned char *)text, strlen(text), &e);
  if (!p)
    fprintf(stderr, "E%u at %u: %s\n", e.code, e.at.start, e.message);
  REQUIRE(p);
  return p;
}
static bool account(const Case *c, uint64_t k, uint64_t n, uint64_t from,
                    uint64_t sum, uint64_t *value) {
  Byte a[512];
  uint64_t s = sum, r = 5, i = from;
  for (uint64_t j = 0; j < n; j++)
    a[j] = (Byte)((j * 167 + k * 59) % 256);
  for (; i < n; i++) {
    const uint64_t was = s;
    a[i] = c->model(a[i], &s, &r);
    if (s < was)
      return false;
  }
  uint64_t t = ((s * 3) * 31 + r) * 31 + i;
  for (uint64_t j = 0; j < n; j++)
    t = t * 31 + a[j];
  *value = t;
  return true;
}
#if RUNS_NATIVE
static Loaded loaded;
static bool as_told(const Outcome *out, bool fine, uint64_t value,
                    const Error *e) {
  return !out->broken && out->trapped == !fine &&
         (fine ? out->value == value
               : out->code == e->code && out->start == e->at.start &&
                     out->end == e->at.end);
}
#endif
static unsigned traps;
static void runs(const Case *c, uint64_t k, uint64_t n, uint64_t from,
                 uint64_t sum) {
  uint64_t value = 0, other;
  Error e;
  Program *p = build(c, k, n, from, sum);
  const bool fine = evaluate(p, &value, &e);
  if (c->model) {
    REQUIRE(account(c, k, n, from, sum, &other) == fine);
    REQUIRE(!fine || other == value);
  }
  traps += !fine;
#if RUNS_NATIVE
  const Outcome out = run_call(&loaded, loaded.entry[0],
                               (const uint64_t[8]){k, n, from, sum});
  REQUIRE(as_told(&out, fine, value, &e));
#endif
  release(p);
}
/* Claims of the right code, each with one thing that is not so. */
static void claims(void *context, unsigned function, Claim *made) {
  (void)context;
  if (function)
    return;
  Layout layout;
  layout_all(&taken->ir, &layout);
  Witness *w = witness_open(&taken->ir, &layout);
  REQUIRE(w && witness_function(w, 0, made));
  Claim claim = *made;
  Widened one = *made->widened, two[2] = {one, one};
  claim.widened = &one;
#define WRONG(member, is)                                                      \
  do {                                                                         \
    one = *made->widened;                                                      \
    one.member = (is);                                                         \
    REQUIRE(!witness_function(w, 0, &claim));                                  \
  } while (0)
  WRONG(before, one.before + 1);
  WRONG(before, 0);
  WRONG(before, claim.blocks);
  WRONG(before, UINT32_MAX);
  WRONG(at, one.at + 1);
  WRONG(at, one.at - 1);
  WRONG(at, 0);
  WRONG(at, UINT32_MAX);
  WRONG(base, one.length);
  WRONG(length, one.base);
  WRONG(base, 0);
  WRONG(length, 0);
  WRONG(base, 16);
  WRONG(length, UINT32_MAX);
  claim.widened = two;
  claim.nwidened = 2;
  REQUIRE(!witness_function(w, 0, &claim));
  claim.nwidened = 0;
  REQUIRE(!witness_function(w, 0, &claim));
  witness_close(w);
}
/* Turns every bit of the code of the loop, whose length its own first jump
   tells. What the witness still takes has to do the same as before. */
static void bits(void *context, unsigned function, Claim *made) {
  const Case *c = context;
  if (function)
    return;
  Layout layout;
  layout_all(&taken->ir, &layout);
  Witness *w = witness_open(&taken->ir, &layout);
  unsigned char *code = malloc(made->size);
  REQUIRE(w && code);
  Claim claim = *made;
  claim.code = code;
  uint32_t end = made->widened->at;
  while (made->code[end] != 0x0f || made->code[end + 1] != 0x85)
    end++;
  end += 6 + made->code[end + 2] + 256u * made->code[end + 3];
  REQUIRE(end > made->widened->at + 40 && end < made->size);
  for (uint32_t at = made->widened->at; at < end; at++)
    for (unsigned bit = 0; bit < 8; bit++) {
      memcpy(code, made->code, made->size);
      code[at] ^= (unsigned char)(1u << bit);
      tried++;
      if (!witness_function(w, 0, &claim))
        continue;
      kept++;
#if RUNS_NATIVE
      unsigned char *there = loaded.text + loaded.entry[0] + at;
      const unsigned char was = *there;
      REQUIRE(was == made->code[at]);
      REQUIRE(!mprotect(loaded.text, loaded.room, PROT_READ | PROT_WRITE));
      *there = code[at];
      REQUIRE(!mprotect(loaded.text, loaded.room, PROT_READ | PROT_EXEC));
      runs(c, 3, 300, 0, 0);
      runs(c, 4, 47, 1, 9);
      REQUIRE(!mprotect(loaded.text, loaded.room, PROT_READ | PROT_WRITE));
      *there = was;
      REQUIRE(!mprotect(loaded.text, loaded.room, PROT_READ | PROT_EXEC));
#endif
    }
  (void)c;
  free(code);
  witness_close(w);
}
static void check(const Case *c) {
  Program *p = build(c, 1, 100, 0, 0);
  Error e;
  Object object, again;
  Observer o = {.claimed = look};
  REQUIRE(emit_observed(p, find_target("x86_64-linux"), &object, &e, &o));
  if (o.repeated)
    fprintf(stderr, "made again: %s\n", o.reason);
  REQUIRE(!o.repeated && wide == c->wide);
#if RUNS_NATIVE
  REQUIRE(run_load(&loaded, &object, NULL, 0));
#endif
  for (unsigned n = 0; n < LENGTHS; n++)
    for (unsigned from = 0; from < STARTS; from++)
      for (unsigned s = 0; s < SUMS; s++)
        runs(c, n + s, lengths[n], starts[from], sums[s]);
  if (wide) {
    taken = p;
    o = (Observer){.claimed = claims};
    REQUIRE(emit_observed(p, find_target("x86_64-linux"), &again, &e, &o));
    free_object(&again);
    Case copy = *c;
    o = (Observer){.context = &copy, .claimed = bits};
    REQUIRE(emit_observed(p, find_target("x86_64-linux"), &again, &e, &o));
    free_object(&again);
  }
  free_object(&object);
  release(p);
}
int main(void) {
  for (unsigned k = 0; k < sizeof cases / sizeof *cases; k++)
    check(&cases[k]);
  REQUIRE(traps > 100 && tried > 10000 && kept < tried / 50);
  printf("%u changes of the code, %u of them of no effect; %u traps\n", tried,
         kept, traps);
  return 0;
}
