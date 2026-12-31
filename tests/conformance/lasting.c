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
static uint64_t counted(uint64_t k) { return k + 16; }
static uint64_t by_two(uint64_t k) { return 40 + k + 4; }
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
    /* The counter changes before the element is read, and twice. */
    {1,
     "let mut a=array(9) a[0]=k " LOOP(
         "0", "8") "i=i+1 a[i]=a[i-1]+2} a[8]",
     counted},
    {0,
     "let mut a=array(10) a[0]=k " LOOP(
         "1", "9") "a[i]=a[i-1]+4 i=i+1 i=i+1} a[7]*10+a[1]",
     by_two},
    /* One element in two places of a turn, with writes between them. */
    {1,
     "let mut a=array(9) let mut b=array(9) let mut c=0 a[3]=k a[4]=5 " LOOP(
         "2", "7") "c=wrapping_add(wrapping_mul(c,3),a[i+1]) b[i-2]=a[i-1] "
                   "b[i+2]=a[i+2] a[i+2]=wrapping_mul(b[i+2],a[i+1]) i=i+1} "
                   "c+a[8]",

     NULL},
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
/* Turns every bit of the code. What the witness still takes has to do the same. */
static unsigned tried, taken;
#if RUNS_NATIVE
static Loaded loaded;
static void same_as(const char *body, uint64_t k);
#endif
static void bits(void *context, unsigned function, Claim *made) {
  const char *body = context;
  if (function || !made->nlasting)
    return;
  Program *p = build(body, 1);
  Layout layout;
  layout_all(&p->ir, &layout);
  Witness *w = witness_open(&p->ir, &layout);
  unsigned char *code = malloc(made->size);
  REQUIRE(w && code);
  memcpy(code, made->code, made->size);
  Claim claim = *made;
  claim.code = code;
  for (uint32_t at = 0; at < made->size; at++)
    for (unsigned bit = 0; bit < 8; bit++) {
      code[at] ^= (unsigned char)(1u << bit);
      tried++;
      if (witness_function(w, 0, &claim)) {
        taken++;
#if RUNS_NATIVE
        unsigned char *there = loaded.text + loaded.entry[0] + at;
        REQUIRE(!mprotect(loaded.text, loaded.room, PROT_READ | PROT_WRITE));
        *there ^= (unsigned char)(1u << bit);
        REQUIRE(!mprotect(loaded.text, loaded.room, PROT_READ | PROT_EXEC));
        for (uint64_t k = 0; k < ARGUMENT; k++)
          same_as(body, k);
        REQUIRE(!mprotect(loaded.text, loaded.room, PROT_READ | PROT_WRITE));
        *there ^= (unsigned char)(1u << bit);
        REQUIRE(!mprotect(loaded.text, loaded.room, PROT_READ | PROT_EXEC));
#endif
      }
      code[at] ^= (unsigned char)(1u << bit);
    }
  free(code);
  witness_close(w);
  release(p);
}
/* Reads that the generator never makes: of a slice, whose length only a check
   tells. The code of a function without such a claim gets them at the end of
   the block before its loop, which changes nothing in the slice. */
static const char early[] =
    "fn go(a:u64[],k:u64,n:u64)->u64{let mut i=0 let mut s=a[k] while i<n{"
    "s=wrapping_add(s,1) i=i+1} wrapping_add(s,a[k])}"
    "fn main()->u64{let mut a=array(9) go(a[..],2,3)}";
enum { EARLY_ROOM = 1024, EARLY = 2 };
/* mov reg, [base + 8 * index + distance], in its shortest form. */
static unsigned read_early(unsigned char *to, unsigned reg, unsigned base,
                           unsigned index, int distance) {
  const bool far = distance || base % 8 == 5;
  to[0] = (unsigned char)(0x48 | (reg / 8 * 4) | (index / 8 * 2) | base / 8);
  to[1] = 0x8b;
  to[2] = (unsigned char)((far ? 0x44 : 0x04) | reg % 8 * 8);
  to[3] = (unsigned char)(0xc0 | index % 8 * 8 | base % 8);
  if (far)
    to[4] = (unsigned char)distance;
  return far ? 5 : 4;
}
static bool takes(Witness *w, const Claim *made, const Lasting *l, unsigned n,
                  const int reads[EARLY], unsigned nreads) {
  unsigned char code[EARLY_ROOM];
  uint32_t block[16];
  Link links[16];
  REQUIRE(made->size + 5 * EARLY <= EARLY_ROOM && made->blocks < 16 &&
          made->nlinks <= 16 && made->place[0] >= PLACE_REG &&
          made->place[2] >= PLACE_REG);
  uint32_t at = made->block[1];
  if (made->code[at - 2] == 0xeb)
    at -= 2; /* the way into the loop stays the last */
  memcpy(code, made->code, at);
  unsigned more = 0;
  for (unsigned k = 0; k < nreads; k++)
    more += read_early(code + at + more, l->reg, made->place[0] - PLACE_REG,
                       made->place[2] - PLACE_REG, 8 * reads[k]);
  memcpy(code + at + more, made->code + at, made->size - at);
  /* The check of a[k] goes over them to its trap. */
  unsigned jumps = 0;
  for (uint32_t j = 0; j + 6 <= at; j++)
    if (code[j] == 0x0f && (code[j + 1] & 0xf0) == 0x80) {
      code[j + 2] = (unsigned char)(code[j + 2] + more);
      REQUIRE(code[j + 2] >= more);
      jumps++;
    } else if ((code[j] & 0xf0) == 0x70 && j + 2u + code[j + 1] > at &&
               j + 2u + code[j + 1] < made->size && code[j + 1] < 100) {
      code[j + 1] = (unsigned char)(code[j + 1] + more);
      jumps++;
    }
  REQUIRE(jumps == 1);
  for (uint32_t b = 0; b <= made->blocks; b++)
    block[b] = made->block[b] + (b ? more : 0);
  for (uint32_t k = 0; k < made->nlinks; k++) {
    links[k] = made->links[k];
    links[k].at += links[k].at >= at ? more : 0;
  }
  Claim claim = *made;
  claim.code = code;
  claim.size += more;
  claim.block = block;
  claim.links = links;
  claim.lasting = l;
  claim.nlasting = n;
  return witness_function(w, 0, &claim);
}
static void reads(void *context, unsigned function, Claim *made) {
  const IR *p = context;
  if (function)
    return;
  Layout layout;
  layout_all(p, &layout);
  Witness *w = witness_open(p, &layout);
  REQUIRE(w && !made->nlasting && made->blocks == 4);
  Lasting l[EARLY] = {{.first = 1, .last = 2, .index = 2, .type = U64}};
  static const int here[EARLY] = {0, 0}, next[EARLY] = {1, 1},
                   before[EARLY] = {-1, -1};
  /* A register that nothing else is in. */
  for (l->reg = 1; l->reg < 16 && !takes(w, made, l, 1, here, 1); l->reg++)
    ;
  REQUIRE(l->reg < 16);
  const Lasting right = l[0];
  l->past = 1; /* a[k] says nothing of the one behind it */
  REQUIRE(!takes(w, made, l, 1, next, 1));
  l->past = -1; /* nor that there is one before */
  REQUIRE(!takes(w, made, l, 1, before, 1));
  l[0] = right; /* another element, none, one too many */
  REQUIRE(!takes(w, made, l, 1, next, 1));
  REQUIRE(!takes(w, made, l, 1, here, 0));
  REQUIRE(!takes(w, made, l, 1, here, 2));
  REQUIRE(!takes(w, made, l, 0, here, 1));
  l->type = I64; /* its elements are none of these */
  REQUIRE(!takes(w, made, l, 1, here, 1));
  l[0] = l[1] = right; /* one register twice */
  REQUIRE(!takes(w, made, l, 2, here, 2));
  witness_close(w);
}
static void by_hand(void) {
  Error e;
  Object object;
  source = early;
  Program *p = compile((const unsigned char *)early, sizeof early - 1, &e);
  REQUIRE(p);
  Observer o = {.context = &p->ir, .claimed = reads};
  REQUIRE(emit_observed(p, find_target("x86_64-linux"), &object, &e, &o));
  free_object(&object);
  release(p);
}
static unsigned traps;
#if RUNS_NATIVE
static void same_as(const char *body, uint64_t k) {
  uint64_t value = 0;
  Error e;
  Program *q = build(body, k);
  const bool fine = evaluate(q, &value, &e);
  const Outcome out =
      run_call(&loaded, loaded.entry[0], (const uint64_t[8]){k});
  REQUIRE(!out.broken && out.trapped == !fine);
  REQUIRE(fine ? out.value == value
               : out.code == e.code && out.start == e.at.start &&
                     out.end == e.at.end);
  release(q);
}
#endif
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
  REQUIRE(run_load(&loaded, &object, NULL, 0));
#endif
  for (uint64_t k = 0; k < ARGUMENT; k++) {
    uint64_t value = 0;
    Program *q = build(c->body, k);
    const bool fine = evaluate(q, &value, &e);
    REQUIRE(!c->same || (fine && value == c->same(k)));
    traps += !fine;
#if RUNS_NATIVE
    same_as(c->body, k);
#endif
    release(q);
  }
  char body[1024];
  REQUIRE(strlen(c->body) < sizeof body);
  strcpy(body, c->body);
  o = (Observer){.context = body, .claimed = bits};
  REQUIRE(emit_observed(p, find_target("x86_64-linux"), &again, &e, &o));
  free_object(&again);
  free_object(&object);
  release(p);
}
static unsigned pick(unsigned n) {
  static uint64_t state = 1;
  state = state * UINT64_C(6364136223846793005) + UINT64_C(1442695040888963407);
  return (unsigned)(state >> 40) % n;
}
/* Loops of random reads and writes beside each other. No claim may be one that
   the witness refuses, which would cost the function all that it leaves out. */
static void loops(unsigned programs) {
  static const char *const types[] = {"u64", "u8", "i32", "u32"};
  unsigned with = 0;
  while (programs--) {
    const char *type = types[pick(4)];
    char body[1024];
    size_t n = (size_t)snprintf(
        body, sizeof body,
        "let mut a=array(%s,9) let mut b=array(%s,9) let mut j=0 "
        "while j<9{a[j]=cast(%s,k*j) b[j]=a[j] j=j+1} "
        "let mut s=a[0] let mut i=2 while i<7{",
        type, type, type);
    const unsigned steps = 2 + pick(4);
    for (unsigned k = 0; k < steps; k++) {
      char from[2][16], to[16];
      for (unsigned m = 0; m < 3; m++) {
        const char array = pick(3) ? 'a' : 'b', sign = pick(2) ? '+' : '-';
        snprintf(m < 2 ? from[m] : to, sizeof to, "%c[i%c%u]", array, sign,
                 pick(3));
      }
      switch (pick(3)) {
      case 0:
        n += (size_t)snprintf(body + n, sizeof body - n,
                              "s=wrapping_add(wrapping_mul(s,%s),%s) ", from[0],
                              from[1]);
        break;
      case 1:
        n += (size_t)snprintf(body + n, sizeof body - n, "%s=%s ", to, from[0]);
        break;
      default:
        n += (size_t)snprintf(body + n, sizeof body - n,
                              "%s=wrapping_add(%s,%s) ", to, from[0], from[1]);
      }
    }
    snprintf(body + n, sizeof body - n,
             "i=i+1} j=0 while j<9{s=wrapping_add(wrapping_mul(s,a[j]),b[j]) "
             "j=j+1} if s>a[1]{return 1} if s==b[2]{return 2} 3");
    Program *p = build(body, 1);
    Error e;
    Object object;
    Observer o = {.context = p, .claimed = look};
    REQUIRE(emit_observed(p, find_target("x86_64-linux"), &object, &e, &o));
    if (o.repeated)
      fprintf(stderr, "made again: %s\n", o.reason);
    REQUIRE(!o.repeated);
    with += kept > 0;
#if RUNS_NATIVE
    REQUIRE(run_load(&loaded, &object, NULL, 0));
    for (uint64_t k = 0; k < 3; k++)
      same_as(body, k);
#endif
    free_object(&object);
    release(p);
  }
  REQUIRE(with > 100);
}
int main(void) {
  for (unsigned k = 0; k < sizeof cases / sizeof *cases; k++)
    check(&cases[k]);
  by_hand();
  loops(2000);
  REQUIRE(tried > 10000 && taken < tried / 50);
  REQUIRE(traps > 2 * ARGUMENT && forged > 100);
  printf("claims refused: %u; of %u changes of the code %u have no effect\n",
         forged, tried, taken);
  return 0;
}
