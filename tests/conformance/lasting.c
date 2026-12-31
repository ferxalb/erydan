/* Elements that a loop keeps in a register from one turn to the next. For each
   program: in how many registers, and what the code gives beside the
   interpreter and an account in C, with the place and the code of a trap. Then
   claims that are wrong, for code that is right: each part of the claim of an
   element is changed, and the witness has to refuse it. Code runs only on Linux
   and macOS on x86-64. */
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
typedef struct {
  unsigned kept;
  const char *body; /* of go(k: u64) -> u64 */
  uint64_t (*same)(uint64_t k);
} Case;
enum { ARGUMENT = 9 };
/* What the programs do, written again. Every k is below ARGUMENT. */
static uint64_t running(uint64_t k) {
  uint64_t a[16] = {0};
  for (unsigned i = 0; i < 16; i++)
    a[i] = i * k + 1;
  for (unsigned i = 1; i < 16; i++)
    a[i] = (a[i] + a[i - 1]) % 1000;
  return a[15] * 1000 + a[7];
}
static uint64_t bytes(uint64_t k) {
  uint8_t a[20] = {(uint8_t)(200 + k)};
  uint64_t t = 0;
  for (unsigned i = 1; i < 20; i++) {
    a[i] = (uint8_t)(a[i - 1] * 7 + i);
    t = t * 3 + a[i - 1];
  }
  return t;
}
static uint64_t negative(uint64_t k) {
  int32_t a[9] = {(int32_t)k - 5};
  int64_t t = 0;
  for (int i = 1; i < 9; i++) {
    a[i] = a[i - 1] * 2 - i;
    t += a[i - 1];
  }
  return (uint64_t)(t + 100000);
}
static uint64_t stride(uint64_t k) {
  uint64_t a[12] = {k, 5};
  for (unsigned i = 2; i < 12; i += 2)
    a[i] = a[i - 2] * 3 + 1;
  return a[10] * 7 + a[1];
}
static uint64_t ahead(uint64_t k) { /* what one turn reads the next has */
  uint64_t a[8] = {0}, t = 0;
  for (unsigned i = 0; i < 8; i++)
    a[i] = i * i + k;
  for (unsigned i = 0; i < 7; i++)
    t = t * 5 + (a[i] ^ a[i + 1]);
  return t;
}
static uint64_t skipped(uint64_t k) { /* no turn at all for a small k */
  uint64_t a[8] = {3, 4}, t = 0;
  for (unsigned i = 1; i < k; i++) {
    a[i] = a[i - 1] + i;
    t += a[i];
  }
  return t * 10 + a[0];
}
static uint64_t two(uint64_t k) {
  uint64_t a[9] = {k}, b[9] = {1};
  for (unsigned i = 1; i < 9; i++) {
    a[i] = a[i - 1] + 2;
    b[i] = b[i - 1] * 3 % 101;
  }
  return a[8] * 1000 + b[8];
}
static uint64_t again(uint64_t k) { /* the loop is entered many times */
  uint64_t a[6] = {1, 2, 3, 4, 5, 6};
  for (unsigned r = 0; r < k; r++)
    for (unsigned i = 1; i < 6; i++)
      a[i] = (a[i] * 3 + a[i - 1]) % 997;
  return a[5] * 1000 + a[1];
}
static uint64_t written_twice(uint64_t k) {
  uint64_t a[8] = {k};
  for (unsigned i = 1; i < 8; i++) {
    a[i] = a[i - 1] + 1;
    a[k % 8] = 9;
  }
  return a[7];
}
static uint64_t aliased(uint64_t k) {
  uint64_t a[8] = {k};
  for (unsigned i = 1; i < 8; i++) {
    a[i] = a[i - 1] + 1;
    a[i - 1] = 3;
  }
  return a[7] * 10 + a[2];
}
static uint64_t heap(uint64_t k) {
  uint64_t a[8] = {k};
  for (unsigned i = 1; i < 8; i++)
    a[i] = a[i - 1] + 4;
  return a[7];
}
#define LOOP(from, to) "let mut i=" from " while i<" to "{"
static const Case cases[] = {
    {1,
     "let mut a=array(16) " LOOP("0", "len(a)") "a[i]=i*k+1 i=i+1} i=1 "
     "while i<len(a){a[i]=(a[i]+a[i-1])%1000 i=i+1} a[15]*1000+a[7]",
     running},
    /* The read twice, and both sides of the sum exchanged. */
    {1,
     "let mut a=array(u8,20) a[0]=cast(u8,200+k) let mut t=0 " LOOP(
         "1", "20") "a[i]=wrapping_add(wrapping_mul(a[i-1],7u8),cast(u8,i)) "
                    "t=t*3+cast(u64,a[i-1]) i=i+1} t",
     bytes},
    {1,
     "let mut a=array(i32,9) a[0]=cast(i32,k)-5i32 let mut t=0i64 " LOOP(
         "1", "9") "a[i]=a[i-1]*2i32-cast(i32,i) t=t+cast(i64,a[i-1]) i=i+1} "
                   "cast(u64,t+100000i64)",
     negative},
    {1,
     "let mut a=array(12) a[0]=k a[1]=5 " LOOP(
         "2", "12") "a[i]=a[i-2]*3+1 i=i+2} a[10]*7+a[1]",
     stride},
    {1,
     "let mut a=array(8) " LOOP("0", "8") "a[i]=i*i+k i=i+1} let mut t=0 i=0 "
     "while i<7{t=t*5+(a[i]^a[i+1]) i=i+1} t",
     ahead},
    {1,
     "let mut a=array(9) a[0]=3 a[1]=4 let mut t=0 " LOOP(
         "1", "k") "a[i]=a[i-1]+i t=t+a[i] i=i+1} t*10+a[0]",
     skipped},
    {2,
     "let mut a=array(9) let mut b=array(9) a[0]=k b[0]=1 " LOOP(
         "1", "9") "a[i]=a[i-1]+2 b[i]=b[i-1]*3%101 i=i+1} a[8]*1000+b[8]",
     two},
    {1,
     "let mut a=[1,2,3,4,5,6] let mut r=0 while r<k{" LOOP(
         "1", "6") "a[i]=(a[i]*3+a[i-1])%997 i=i+1} r=r+1} a[5]*1000+a[1]",
     again},
    /* Another write that may reach it, before or after. */
    {0,
     "let mut a=array(8) a[0]=k " LOOP(
         "1", "8") "a[i]=a[i-1]+1 a[k%8]=9 i=i+1} a[7]",
     written_twice},
    {0,
     "let mut a=array(8) a[0]=k " LOOP(
         "1", "8") "a[i]=a[i-1]+1 a[i-1]=3 i=i+1} a[7]*10+a[2]",
     aliased},
    /* Nothing says how long it is where the loop begins. */
    {0,
     "let mut a=own(8) a[0]=k " LOOP("1", "8") "a[i]=a[i-1]+4 i=i+1} a[7]",
     heap},
    /* The first turn traps before it reads: below 0, and past the end. */
    {0, "let mut a=array(8) " LOOP("0", "8") "a[i]=a[i-1]+k i=i+1} a[7]", NULL},
    {0, "let mut a=array(1) " LOOP("2", "9") "a[i]=a[i-1]+k i=i+1} a[0]", NULL},
    /* The read of the first turn is of the last element there is. */
    {1, "let mut a=array(1) " LOOP("1", "9") "a[i]=a[i-1]+k i=i+1} a[0]", NULL},
    /* A step that no turn repeats, or none. */
    {0,
     "let mut a=array(8) a[0]=k " LOOP(
         "1", "8") "a[i]=a[i-1]+4 i=i+1 i=i+k-k} a[7]",
     heap},
    /* The check in a later turn that comes first. */
    {1,
     "let mut a=array(4) a[0]=k " LOOP(
         "1", "4") "a[i]=a[i-1]*4%(17-a[i-1]) i=i+1} a[3]",
     NULL}};
static unsigned kept, forged;
static void look(void *context, unsigned k, Claim *c) {
  if (!k)
    kept = c->nlasting;
  (void)context;
}
/* Every claim that differs in one thing from the one that holds. */
static void wrong(void *context, unsigned function, Claim *made) {
  const IR *p = context;
  if (function || !made->nlasting)
    return;
  Layout layout;
  layout_all(p, &layout);
  Witness *w = witness_open(p, &layout);
  Lasting lasting[LASTING];
  memcpy(lasting, made->lasting, made->nlasting * sizeof *lasting);
  Claim claim = *made;
  claim.lasting = lasting;
  REQUIRE(w && witness_function(w, 0, &claim));
  for (uint32_t k = 0; k < made->nlasting; k++) {
    const Lasting right = lasting[k];
    Lasting other[14];
    for (unsigned n = 0; n < 14; n++)
      other[n] = right;
    other[0].first = 0;
    other[1].last = made->blocks;
    other[2].last = right.first; /* the body reads it without a claim */
    other[3].first = right.last;
    other[4].before = right.first;
    other[5].before = made->blocks;
    other[6].reg = right.reg == 3 ? 5 : 3;
    other[7].reg = 4; /* rsp */
    other[8].base = made->values;
    other[9].base = right.index;
    other[10].index = made->values;
    other[11].past++;
    other[12].past--;
    other[13].type = right.type == U64 ? I64 : U64;
    for (unsigned n = 0; n < 14; n++) {
      lasting[k] = other[n];
      REQUIRE(!witness_function(w, 0, &claim));
      forged++;
    }
    lasting[k] = right;
  }
  /* One element less than there is, and one twice. */
  claim.nlasting--;
  REQUIRE(!witness_function(w, 0, &claim));
  claim.nlasting = made->nlasting + 1;
  lasting[made->nlasting] = lasting[0];
  REQUIRE(!witness_function(w, 0, &claim));
  witness_close(w);
}
static Program *build(const char *body, uint64_t k) {
  static char text[2048];
  snprintf(text, sizeof text,
           "fn go(k:u64)->u64{%s}fn main()->u64{go(%" PRIu64 ")}", body, k);
  source = text;
  Error e;
  Program *p = compile((const unsigned char *)text, strlen(text), &e);
  if (!p)
    fprintf(stderr, "E%u at %u: %s\n", e.code, e.at.start, e.message);
  REQUIRE(p);
  return p;
}
static unsigned traps;
static void check(const Case *c) {
  Program *p = build(c->body, 1);
  Error e;
  Object object;
  Observer o = {.context = p, .claimed = look};
  REQUIRE(emit_observed(p, find_target("x86_64-linux"), &object, &e, &o));
  REQUIRE(!o.repeated && kept == c->kept);
  Object again;
  o = (Observer){.context = &p->ir, .claimed = wrong};
  REQUIRE(emit_observed(p, find_target("x86_64-linux"), &again, &e, &o));
  free_object(&again);
#if RUNS_NATIVE
  static Loaded loaded;
  REQUIRE(run_load(&loaded, &object, NULL, 0));
#endif
  for (uint64_t k = 0; k < ARGUMENT; k++) {
    uint64_t value = 0;
    Program *q = build(c->body, k);
    const bool fine = evaluate(q, &value, &e);
    REQUIRE(!c->same || (fine && value == c->same(k)));
    traps += !fine;
#if RUNS_NATIVE
    const Outcome out =
        run_call(&loaded, loaded.entry[0], (const uint64_t[8]){k});
    REQUIRE(!out.broken && out.trapped == !fine);
    REQUIRE(fine ? out.value == value
                 : out.code == e.code && out.start == e.at.start &&
                       out.end == e.at.end);
#endif
    release(q);
  }
  free_object(&object);
  release(p);
}
int main(void) {
  for (unsigned k = 0; k < sizeof cases / sizeof *cases; k++)
    check(&cases[k]);
  REQUIRE(traps > 2 * ARGUMENT && forged > 100);
  printf("claims refused: %u\n", forged);
  return 0;
}
