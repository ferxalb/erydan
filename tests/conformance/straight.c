/* && and || whose right side is computed in any case. Which ones these are:
   only comparisons and what they read, short, and outside of a condition. For
   each source, how many of its operations became one on two truth values, and
   what the interpreter makes of it for every pair of small arguments, against
   the same expression in C. A right side that can trap keeps its branch, so it
   traps only if it is reached. Then the validator gets the operation as another
   one that has no meaning for truth values. tests/fixtures/straight.ery
   compares the interpreter, C and native code. */
#include "../ir_tables.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char *now = "";
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s\n%s\n", __LINE__, #x, now);          \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
enum { MOST = 12 };
typedef struct {
  unsigned joined; /* operations on two truth values in all of the program */
  const char *go;  /* the body of go(a: u64, b: u64) -> bool */
  bool (*same)(uint64_t a, uint64_t b);
} Case;
#define SAME(name, x)                                                          \
  static bool name(uint64_t a, uint64_t b) { return (void)a, (void)b, x; }
SAME(one, a == 3 && b > 7)
SAME(mixed, a == 3 || (b > 7 && a < b))
SAME(left_first, (a == 3 || b > 7) && !(a < b))
SAME(chain, a == 1 || a == 3 || a == 5 || b == 2)
SAME(narrow, (a >= 4 && a <= 9) || a == 11)
SAME(divides, a == 0 || 10 / a == 2)
SAME(inner, a == 3 || (b / 2 == 1 && a > 1))
SAME(reads, a < 4 && a * 2 == b)
SAME(changed, a + 1 == b || b == 5)
SAME(twelve, a == 0 || !!!!!!!!!!(b == 3))
SAME(sums, a<9 && a + 1> b)
static const Case cases[] = {
    {1, "a==3&&b>7", one},
    {2, "a==3||b>7&&a<b", mixed},
    {2, "(a==3||b>7)&&!(a<b)", left_first},
    {3, "a==1||a==3||a==5||b==2", chain},
    /* Numbers without a suffix whose types are found out later. */
    {2, "let c=cast(u8,a) c>=4&&c<=9||c==11", narrow},
    {1, "let r=a==3&&b>7 r", one},
    {1, "let mut x=a x=x+1 let mut y=b x==y||y==5", changed},
    /* In a condition both sides keep a block of their own. */
    {0, "if a==3&&b>7{return true} false", one},
    {0, "let mut r=false while !r&&a==3&&b>7{r=true} r", one},
    /* Nor in the brackets of one. */
    {0, "if (a==3&&b>7){return true} false", one},
    /* What can trap is not run ahead. */
    {0, "a==0||10/a==2", divides},
    {0, "let x=[0,2,4,6] a<4&&x[a]==b", reads},
    {0, "a<9&&a+1>b", sums},
    {1, "a==3||b/2==1&&a>1", inner},
    /* Twelve instructions on the right, and one more. */
    {1, "a==0||!!!!!!!!!!(b==3)", twelve},
    {0, "a==0||!!!!!!!!!!!(b!=3)", twelve}};
static unsigned joined(const IR *p) {
  unsigned n = 0;
  for (unsigned k = 0; k < p->count; k++)
    n +=
        (p->ins[k].op == BAND || p->ins[k].op == BOR) && p->ins[k].type == BOOL;
  return n;
}
static Program *build(const char *text) {
  Error e;
  now = text;
  Program *p = compile((const unsigned char *)text, strlen(text), &e);
  if (!p)
    fprintf(stderr, "E%u %u %u %s\n", e.code, e.at.start, e.at.end, e.message);
  REQUIRE(p);
  return p;
}
static void meaning(const Case *c) {
  char text[1024];
  snprintf(
      text, sizeof text,
      "fn go(a:u64,b:u64)->bool{%s} fn main()->u64{let mut n=0 "
      "let mut a=0 while a<%d{let mut b=0 while b<%d{n=n*3 "
      "n=wrapping_mul(n,1) if go(a,b){n=n+1} n=n%%1000003 b=b+1} a=a+1} n}",
      c->go, MOST, MOST);
  Program *p = build(text);
  REQUIRE(joined(&p->ir) == c->joined);
  uint64_t want = 0, got = 0;
  for (uint64_t a = 0; a < MOST; a++)
    for (uint64_t b = 0; b < MOST; b++)
      want = (want * 3 + c->same(a, b)) % 1000003;
  Error e;
  REQUIRE(evaluate(p, &got, &e) && got == want);
  release(p);
}
/* Truth values have these two operations and no other of their kind. */
static void validated(void) {
  Program *p = build("fn go(a:u64,b:u64)->bool{a==3&&b>7} "
                     "fn main()->u64{if go(3,8){return 1} 0}");
  static const struct {
    unsigned char op;
    bool may;
  } as[] = {{BAND, true}, {BOR, true},   {BXOR, false}, {ADD, false},
            {MUL, false}, {WADD, false}, {WSUB, false}, {WMUL, false},
            {SHL, false}, {SHR, false}};
  for (unsigned n = 0; n < sizeof as / sizeof *as; n++) {
    IR other = {0};
    ir_copy(&other, &p->ir);
    for (unsigned k = 0; k < other.count; k++)
      if (other.ins[k].op == BAND)
        other.ins[k].op = as[n].op;
    REQUIRE(validate(&other) == as[n].may);
    ir_discard(&other);
  }
  IR other = {0};
  ir_copy(&other, &p->ir);
  for (unsigned k = 0; k < other.count; k++)
    if (other.ins[k].op == BAND) /* of a number and a truth value */
      other.ins[k].arg[0] = other.f[0].first;
  REQUIRE(!validate(&other));
  ir_discard(&other);
  release(p);
}
/* The first trap is the one of the side that is reached. */
static void traps(void) {
  uint64_t v;
  Error e;
  Program *p = build("fn main()->u64{let z=0 if z==1&&1/z==1{return 1} "
                     "let r=z==0||1/z==1 if r{return 2} 3}");
  REQUIRE(evaluate(p, &v, &e) && v == 2);
  release(p);
  p = build("fn main()->u64{let z=0 let r=1/z==1&&z==0 if r{return 2} 3}");
  REQUIRE(!evaluate(p, &v, &e) && e.code == 402);
  release(p);
}
int main(void) {
  for (unsigned k = 0; k < sizeof cases / sizeof *cases; k++)
    meaning(&cases[k]);
  validated();
  traps();
  return 0;
}
