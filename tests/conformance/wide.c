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
static Byte spare(Byte c, uint64_t *s, uint64_t *r) {
  (void)c;
  (void)r;
  *s = *s > UINT64_MAX - 30 ? *s + 30 : *s + 1; /* less is a trap */
  return 7;
}
static Byte chain_or(Byte c, uint64_t *s, uint64_t *r) {
  if (c >= 48 && c <= 57)
    *s += (Byte)(c - 48);
  else if (c == 44 || c == 59)
    *r += 1;
  return c;
}
static Byte branch3_or(Byte c, uint64_t *s, uint64_t *r) {
  *s += c;
  if (c >= 65 && c <= 90)
    c = (Byte)(c + 32);
  else if (c >= 97 && c <= 122)
    c = (Byte)(c - 32);
  else if (c == 44 || c == 59)
    *r += 1;
  return c;
}
static Byte cond3_or(Byte c, uint64_t *s, uint64_t *r) {
  (void)r;
  if (c >= 48 && c <= 57)
    *s += (Byte)(c - 48);
  else if (c >= 65 && c <= 90)
    *s += (Byte)(c - 55);
  else if (c >= 97 && c <= 122)
    *s += (Byte)(c - 87);
  else if (c == 44 || c == 59)
    *s += 1;
  return c;
}
static Byte rev_sub(Byte c, uint64_t *s, uint64_t *r) {
  (void)r;
  if (c >= 48 && c <= 57)
    *s += (Byte)(57 - c);
  return c;
}
static Byte rev_sub_all(Byte c, uint64_t *s, uint64_t *r) {
  (void)r;
  *s += (Byte)(255 - c);
  return c;
}
static Byte pairs(Byte c, uint64_t *s, uint64_t *r) {
  (void)r;
  *s += c;
  return c == 65 || c == 66 || c == 70 || c == 71 || c == 75 || c == 76 ||
                 c == 80 || c == 81
             ? (Byte)(c + 32)
             : c;
}
static const Case cases[] = {
    /* The same change of ranges of two bytes. */
    {true,
     "let c=a[i] s=s+cast(u64,c) if c==65u8||c==66u8{a[i]=c+32u8} "
     "if c==70u8||c==71u8{a[i]=c+32u8} if c==75u8||c==76u8{a[i]=c+32u8} "
     "if c==80u8||c==81u8{a[i]=c+32u8}",
     pairs},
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
    /* A sum that only the turn uses, of a variable that the code looks at. */
    {true, "let x=s+30 a[i]=7u8 s=s+1", spare},
    /* More constants, else-if with ||, more than four ranges, and k - c. */
    {true,
     "let c=a[i] if c>=48u8&&c<=57u8{s=s+cast(u64,c-48u8)}"
     "else if c==44u8||c==59u8{r=r+1}",
     chain_or},
    {true,
     "let c=a[i] if c>=65u8&&c<=90u8{a[i]=c+32u8}"
     "else if c>=97u8&&c<=122u8{a[i]=c-32u8}"
     "else if c==44u8||c==59u8{r=r+1} s=s+cast(u64,c)",
     branch3_or},
    {true,
     "let c=a[i] if c>=48u8&&c<=57u8{s=s+cast(u64,c-48u8)}"
     "else if c>=65u8&&c<=90u8{s=s+cast(u64,c-55u8)}"
     "else if c>=97u8&&c<=122u8{s=s+cast(u64,c-87u8)}"
     "else if c==44u8||c==59u8{s=s+1}",
     cond3_or},
    {true, "let c=a[i] if c>=48u8&&c<=57u8{s=s+cast(u64,57u8-c)}", rev_sub},
    {true, "let c=a[i] s=s+cast(u64,255u8-c)", rev_sub_all},
    /* The same of one that it does not look at, which may be too large: always,
       and for one byte. The first turn traps. */
    {false, "let x=s+30 a[i]=7u8", NULL},
    {false, "if a[i]==10u8{let x=s+30} r=r+1", NULL},
    /* One more than a table can hold. */
    {false, "if a[i]>9u8{s=s+256}", NULL},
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
static Program *taken;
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
/* The witness by itself: code that is right for the program that it was made
   from, beside one with another number or slot in one instruction of the loop,
   and with one byte of the single turns changed to go with that. The wide part
   is the old one. */
enum { MORE = 30 };
static unsigned agreed, differed;
static void altered(void *context, unsigned function, Claim *made) {
  const bool summed = *(const bool *)context;
  if (function)
    return;
  IR *p = &taken->ir;
  Layout layout;
  layout_all(p, &layout);
  Witness *w = witness_open(p, &layout);
  unsigned char *code = malloc(made->size);
  REQUIRE(w && code);
  memcpy(code, made->code, made->size);
  Claim claim = *made;
  claim.code = code;
  const unsigned head = p->blocks[made->widened->before].to;
  unsigned last = head;
  for (unsigned b = head; b < made->blocks; b++)
    if (p->blocks[b].term == JUMP && p->blocks[b].to == head)
      last = b;
  REQUIRE(last > head);
  uint32_t single = made->widened->at;
  while (code[single] != 0x0f || code[single + 1] != 0x85)
    single++;
  single += 6 + code[single + 2] + 256u * code[single + 3];
  for (unsigned at = p->blocks[head].first; at < p->blocks[last].end; at++) {
    Inst *i = &p->ins[at];
    const Inst was = *i;
    if (i->op == CONSTANT)
      for (unsigned more = 1; more <= 256; more += 255) {
        unsigned taken_so = 0;
        i->value = was.value + more;
        for (uint32_t byte = single; byte < made->size; byte++) {
          code[byte]++;
          taken_so += witness_function(w, 0, &claim);
          code[byte]--;
        }
        *i = was;
        differed++;
        if (was.value == MORE && more == 1) {
          REQUIRE(taken_so); /* or this would show nothing */
          agreed++;
        } else
          REQUIRE(!taken_so);
      }
    /* The sum that only the turn uses, of the other variable. */
    if (i->op == ADD && p->ins[i->arg[1]].op == CONSTANT &&
        p->ins[i->arg[1]].value == MORE) {
      Inst *load = &p->ins[i->arg[0]];
      const Inst of = *load;
      REQUIRE(load->op == LOAD);
      unsigned taken_so = 0;
      load->target++; /* r comes after s */
      for (uint32_t byte = single; byte < made->size; byte++) {
        const unsigned char old = code[byte];
        for (unsigned v = 1; v < 8; v++) { /* another register */
          code[byte] = (unsigned char)(old ^ v);
          taken_so += witness_function(w, 0, &claim);
          code[byte] = (unsigned char)(old ^ v << 3);
          taken_so += witness_function(w, 0, &claim);
        }
        code[byte] = old;
      }
      *load = of;
      differed++;
      REQUIRE(summed == (taken_so > 0));
    }
  }
  free(code);
  witness_close(w);
}
static void alter(bool summed) {
  const Case c = {true,
                  summed ? "let x=s+30 s=s+200 r=r+1 a[i]=7u8"
                         : "let x=s+30 s=s+200 a[i]=7u8",
                  NULL};
  Error e;
  Object object;
  taken = build(&c, 1, 100, 0, 0);
  Observer o = {.context = &summed, .claimed = altered};
  REQUIRE(emit_observed(taken, find_target("x86_64-linux"), &object, &e, &o));
  free_object(&object);
  release(taken);
}
/* The wide part of one loop before another, which does something else. Neither
   function has a jump over the place where it goes. */
typedef struct {
  unsigned char code[WIDE_BYTES + 32];
  uint32_t size;
  Widened say;
} Part;
static Program *small(const char *body) {
  static char text[1024];
  snprintf(text, sizeof text,
           "fn go(a:mut u8[],sum:u64)->u64{let mut s=sum let mut i=0 "
           "while i<len(a){%s i=i+1} s}"
           "fn main()->u64{let mut a=array(u8,9) go(a[..],1)}",
           body);
  source = text;
  Error e;
  Program *p = compile((const unsigned char *)text, strlen(text), &e);
  REQUIRE(p);
  return p;
}
static bool told_wide;
static void wide_or_not(void *context, unsigned function, Claim *made) {
  (void)context;
  if (function == 1)
    told_wide = made->nwidened;
}
/* Numbers from before the loop. Only a constant itself is one for the witness,
   and whatever else is one keeps the loop as it is and costs nothing more: the
   function is not made again. */
static void before(void) {
  static const struct {
    bool wide;
    const char *is;
  } number[] = {{true, "4"},
               {false, "len(t)"},
               {false, "four()"},
               {false, "sizeof(u32)"},
               {false, "alignof(u32)"}};
  for (unsigned k = 0; k < sizeof number / sizeof *number; k++) {
    static char text[1024];
    snprintf(text, sizeof text,
             "fn four()->u64{4}fn go(a:mut u8[])->u64{let t=array(u8,4) let k=%s let mut s=0 "
             "let mut i=0 while i<len(a){if a[i]==10u8{s=s+k} i=i+1} "
             "s+cast(u64,t[0])}"
             "fn main()->u64{let mut a=[10u8,1u8,10u8] go(a[..])}",
             number[k].is);
    source = text;
    Error e;
    uint64_t value;
    Object object;
    Program *p = compile((const unsigned char *)text, strlen(text), &e);
    REQUIRE(p && evaluate(p, &value, &e) && value == 8);
    Observer o = {.claimed = wide_or_not};
    REQUIRE(emit_observed(p, find_target("x86_64-linux"), &object, &e, &o));
    REQUIRE(!o.repeated && told_wide == number[k].wide);
    free_object(&object);
    release(p);
  }
}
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
  witness_close(w);
}
static uint32_t place_of(const Part *in, uint32_t at, const unsigned char *what,
                         uint32_t n) {
  while (at + n <= in->size && memcmp(in->code + at, what, n))
    at++;
  REQUIRE(at + n <= in->size);
  return at;
}
/* Other bytes at a place in the round, with the two jumps over it and the one
   back as long as they have to be then. */
static void splice(uint32_t at, uint32_t less, const unsigned char *in,
                   uint32_t n) {
  static const unsigned char jump[3][2] = {{0x0f, 0x85}, {0x0f, 0x87}, {0x0f, 0x86}};
  for (unsigned k = 0; k < 3; k++) {
    const uint32_t from = place_of(&part, k < 2 ? 0 : at + less, jump[k], 2) + 2;
    uint32_t far;
    REQUIRE(k == 2 || from + 4 <= at);
    memcpy(&far, part.code + from, 4);
    far += k < 2 ? n - less : less - n;
    memcpy(part.code + from, &far, 4);
  }
  REQUIRE(part.size - less + n <= sizeof part.code);
  memmove(part.code + at + n, part.code + at + less, part.size - at - less);
  if (n)
    memcpy(part.code + at, in, n);
  part.size += n - less;
}
static bool takes(Program *p) {
  Error e;
  Object object;
  Observer o = {.context = &p->ir, .claimed = graft};
  REQUIRE(emit_observed(p, find_target("x86_64-linux"), &object, &e, &o));
  free_object(&object);
  return accepted;
}
/* What holds for both kinds of loop. The round may do what changes nothing, as
   movdqa xmm1, xmm0 at its end, but not double a constant for the next one, as
   paddb xmm4, xmm4. Each jump over the rounds goes to their end. */
static void rounds(Program *p, const Part *right) {
  static const unsigned char idle[] = {0x66, 0x0f, 0x6f, 0xc8},
                             twice[] = {0x66, 0x0f, 0xfc, 0xe4},
                             jump[3][2] = {{0x0f, 0x85}, {0x0f, 0x87}, {0x0f, 0x86}};
  uint32_t end = place_of(right, 0, jump[2], 2); /* to add i, 16 before it */
  while (right->code[end + 1] != 0x83 || right->code[end + 3] != 16)
    REQUIRE(end-- > 0);
  part = *right;
  REQUIRE(takes(p));
  splice(end, 0, idle, sizeof idle);
  REQUIRE(takes(p));
  part = *right;
  splice(end, 0, twice, sizeof twice);
  REQUIRE(!takes(p));
  for (unsigned k = 0; k < 2; k++) {
    part = *right;
    part.code[place_of(right, 0, jump[k], 2) + 2]++;
    REQUIRE(!takes(p));
  }
}
static void emit_small(const char *body, void (*with)(void *, unsigned, Claim *)) {
  Program *p = small(body);
  Error e;
  Object object;
  Observer o = {.context = &p->ir, .claimed = with};
  REQUIRE(emit_observed(p, find_target("x86_64-linux"), &object, &e, &o));
  free_object(&object);
  release(p);
}
static bool fits(const char *body) {
  emit_small(body, graft);
  return accepted;
}
static void grafts(void) {
  static const char loop[] = "s=s+1 a[i]=7u8";
  emit_small(loop, cut);
  REQUIRE(fits(loop));
  REQUIRE(!fits("s=s+1 a[i]=7u8 i=i+1")); /* every other byte */
  REQUIRE(!fits("s=s+1 a[i+1]=7u8"));     /* the next one */
  REQUIRE(!fits("s=s+1 a[i]=8u8"));
  REQUIRE(!fits("s=s+2 a[i]=7u8"));
  Program *p = small(loop);
  const Part whole = part;
  rounds(p, &whole);
  release(p);
  part = whole;
  /* The code and the claim agree, but another register has the address or the
     length. */
  const Part right = part;
  for (unsigned r = right.say.base & 8; r < (right.say.base & 8) + 8; r++) {
    part = right;
    part.say.base = r;
    for (uint32_t at = 0; at + 6 < part.size; at++)
      if (part.code[at] == 0xf3) {
        uint32_t sib = at + 1;
        while (part.code[sib] != 0x0f)
          sib++;
        sib += 3;
        part.code[sib] = (unsigned char)((part.code[sib] & 0xf8) | (r & 7));
      }
    REQUIRE(fits(loop) == (r == right.say.base));
  }
  for (unsigned r = right.say.length & 8; r < (right.say.length & 8) + 8; r++) {
    part = right;
    part.say.length = r;
    const unsigned rex = 0x48 + right.say.length / 8 * 4,
                   form = 0xc0 + right.say.length % 8 * 8;
    unsigned found = 0;
    for (uint32_t at = 0; at + 3 <= part.size; at++)
      if (part.code[at] == rex && part.code[at + 2] == form &&
          (part.code[at + 1] == 0x89 || part.code[at + 1] == 0x39)) {
        part.code[at + 2] = (unsigned char)(0xc0 + r % 8 * 8);
        found++;
      }
    REQUIRE(found == 3 && fits(loop) == (r == right.say.length));
  }
  /* The sum begins with 1 in each lane: mov eax, movd and pshufd for pxor. */
  static const unsigned char none[] = {0x66, 0x45, 0x0f, 0xef, 0xff},
                             ones[] = {0xb8, 1,    1,    1,    1,    0x66,
                                       0x44, 0x0f, 0x6e, 0xf8, 0x66, 0x45,
                                       0x0f, 0x70, 0xff, 0};
  part = right;
  uint32_t at = 0;
  while (at + sizeof none <= part.size && memcmp(part.code + at, none, 5))
    at++;
  REQUIRE(at + sizeof none <= part.size);
  const unsigned more = sizeof ones - sizeof none;
  memmove(part.code + at + sizeof ones, part.code + at + sizeof none,
          part.size - at - sizeof none);
  memcpy(part.code + at, ones, sizeof ones);
  part.size += more;
  unsigned jumps = 0;
  for (uint32_t j = 0; j < at; j++)
    if (part.code[j] == 0x0f && (part.code[j + 1] & 0xf0) == 0x80) {
      part.code[j + 2] = (unsigned char)(part.code[j + 2] + more);
      REQUIRE(part.code[j + 2] >= more);
      jumps++;
    }
  REQUIRE(jumps == 2 && !fits(loop));
  /* The bytes stay what they were. */
  static const char only[] = "s=s+cast(u64,a[i])";
  emit_small(only, cut);
  REQUIRE(fits(only) && !fits("s=s+cast(u64,a[i]) a[i]=7u8"));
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
/* What a turn does with the byte, the state and the two sums, in C. */
typedef void Turn(Byte c, bool *st, uint64_t *s, uint64_t *r);
static bool space(Byte c) { return c == 32 || (c >= 9 && c <= 13); }
static bool digit(Byte c) { return c >= 48 && c <= 57; }
static void words(Byte c, bool *st, uint64_t *s, uint64_t *r) {
  *r += c == 10;
  *s += !space(c) && !*st;
  *st = !space(c);
}
static void in_number(Byte c, bool *st, uint64_t *s, uint64_t *r) {
  (void)r;
  *s += digit(c) && *st;
  *st = digit(c);
}
static void numbers(Byte c, bool *st, uint64_t *s, uint64_t *r) {
  (void)r;
  *s += digit(c) && !*st;
  *st = digit(c);
}
static void in_word(Byte c, bool *st, uint64_t *s, uint64_t *r) {
  (void)r;
  *s += !space(c) && *st;
  *st = !space(c);
}
static void star_first(Byte c, bool *st, uint64_t *s, uint64_t *r) {
  (void)r;
  *s += c == 42 && !*st;
  *st = !space(c);
}
static void star_later(Byte c, bool *st, uint64_t *s, uint64_t *r) {
  (void)r;
  *s += c == 42 && *st;
  *st = !space(c);
}
static void parity(Byte c, bool *st, uint64_t *s, uint64_t *r) {
  (void)r;
  *st = *st != (c == 1);
  *s += *st;
}
/* From k = SPARSE on, the bytes are spaces with 42 at each multiple of 16, so
   that a word begins with the first byte of each vector and of the rest. */
enum { SPARSE = 100 };
static Program *state_program(const char *body, uint64_t k, uint64_t n,
                              uint64_t sum, bool init) {
  static char text[1024];
  const int size = snprintf(
      text, sizeof text,
      "fn go(k:u64,n:u64,from:u64,sum:u64,init:u64)->u64{"
      "let mut a=own(u8,n) let mut j=0 "
      "while j<n{if k<100{a[j]=cast(u8,(j*37+k*13)%%64)}"
      "else{if j%%16==0{a[j]=42u8}else{a[j]=32u8}} j=j+1} "
      "let mut s=sum let mut r=5 let mut st=init!=0 "
      "let mut i=from while i<len(a){%s i=i+1} "
      "let mut t=wrapping_mul(s,3) "
      "t=wrapping_add(wrapping_mul(t,31),r) "
      "t=wrapping_add(wrapping_mul(t,31),i) "
      "if st{t=wrapping_add(t,7)} t} "
      "fn main()->u64{go(%" PRIu64 ",%" PRIu64 ",0,%" PRIu64 ",%d)}",
      body, k, n, sum, init);
  REQUIRE(size > 0 && (size_t)size < sizeof text);
  source = text;
  Error e;
  Program *p = compile((const unsigned char *)text, strlen(text), &e);
  REQUIRE(p);
  return p;
}
/* The same in C, or false if a sum is too large. Tells whether s grew. */
static bool state_account(Turn *turn, uint64_t k, uint64_t n, uint64_t sum,
                          bool st, uint64_t *value, bool *grew) {
  uint64_t s = sum, r = 5;
  for (uint64_t j = 0; j < n; j++) {
    const uint64_t was = s;
    turn(k < SPARSE ? (Byte)((j * 37 + k * 13) % 64) : j % 16 ? 32 : 42, &st,
         &s, &r);
    if (s < was)
      return false;
  }
  *value = ((s * 3) * 31 + r) * 31 + n + (st ? 7 : 0);
  *grew |= s != sum;
  return true;
}
static void stateful(void) {
  static const struct {
    bool wide;
    const char *body;
    Turn *turn;
  } list[] = {
      /* words.ery shape: mode=1, invert=true, direct=1 */
      {true,
       "let c=a[i] if c==10u8{r=r+1} "
       "if c==32u8||(c>=9u8&&c<=13u8){st=false} "
       "else{if !st{s=s+1} st=true}",
       words},
      /* mode=2, invert=false, direct=1 */
      {true,
       "let c=a[i] if c>=48u8&&c<=57u8{if st{s=s+1} st=true} "
       "else{st=false}",
       in_number},
      /* mode=1, invert=false, direct=1 */
      {true,
       "let c=a[i] if c>=48u8&&c<=57u8{if !st{s=s+1} st=true} "
       "else{st=false}",
       numbers},
      /* mode=2, invert=true, direct=1 */
      {true,
       "let c=a[i] if c==32u8||(c>=9u8&&c<=13u8){st=false} "
       "else{if st{s=s+1} st=true}",
       in_word},
      /* mode=1 with non-direct extra sum */
      {true,
       "let c=a[i] if c==32u8||(c>=9u8&&c<=13u8){st=false} "
       "else{if !st&&c==42u8{s=s+1} st=true}",
       star_first},
      /* mode=2 with non-direct extra sum */
      {true,
       "let c=a[i] if c==32u8||(c>=9u8&&c<=13u8){st=false} "
       "else{if st&&c==42u8{s=s+1} st=true}",
       star_later},
      /* State depends on previous state (parity toggle): must stay scalar. */
      {false, "if a[i]==1u8{st=!st} if st{s=s+1}", parity}};
  for (unsigned k = 0; k < sizeof list / sizeof *list; k++) {
    Error e;
    Program *p = state_program(list[k].body, 1, 100, 0, false);
    Object obj;
    Observer o = {.claimed = look};
    REQUIRE(emit_observed(p, find_target("x86_64-linux"), &obj, &e, &o));
    REQUIRE(!o.repeated && wide == list[k].wide);
#if RUNS_NATIVE
    REQUIRE(run_load(&loaded, &obj, NULL, 0));
#endif
    bool grew = false;
    for (unsigned n = 0; n < LENGTHS; n++)
      for (unsigned init = 0; init < 2; init++)
        for (unsigned s = 0; s < SUMS; s++)
          for (unsigned sparse = 0; sparse < 2; sparse++) {
            const uint64_t with = sparse ? SPARSE : n + s;
            Program *q =
                state_program(list[k].body, with, lengths[n], sums[s], init);
            uint64_t want = 0, value = 0;
            const bool fine = state_account(list[k].turn, with, lengths[n],
                                            sums[s], init, &want, &grew);
            REQUIRE(evaluate(q, &value, &e) == fine);
            REQUIRE(!fine || value == want);
#if RUNS_NATIVE
            const Outcome out = run_call(
                &loaded, loaded.entry[0],
                (const uint64_t[8]){with, lengths[n], 0, sums[s], init});
            REQUIRE(as_told(&out, fine, want, &e));
#endif
            release(q);
          }
    REQUIRE(grew);
    free_object(&obj);
    release(p);
  }
}
static void state_grafts(void) {
  static const char a_src[] =
      "fn go(a:mut u8[],init:bool)->u64{"
      "let mut s=0 let mut st=init let mut i=0 "
      "while i<len(a){let c=a[i] "
      "if c==32u8||(c>=9u8&&c<=13u8){st=false} "
      "else{if !st{s=s+1} st=true} i=i+1} s} "
      "fn main()->u64{let mut a=array(u8,9) go(a[..],false)}";
  static const char b_src[] =
      "fn go(a:mut u8[],init:bool)->u64{"
      "let mut s=0 let mut st=init let mut i=0 "
      "while i<len(a){let c=a[i] "
      "if c==32u8||(c>=9u8&&c<=13u8){st=false} "
      "else{if !st&&c==42u8{s=s+1} st=true} i=i+1} s} "
      "fn main()->u64{let mut a=array(u8,9) go(a[..],false)}";
  Error e;
  Object obj;
  Program *pa = compile((const unsigned char *)a_src, sizeof a_src - 1, &e);
  REQUIRE(pa);
  Observer o = {.context = &pa->ir, .claimed = cut};
  REQUIRE(emit_observed(pa, find_target("x86_64-linux"), &obj, &e, &o));
  free_object(&obj);
  const Part right = part;
  rounds(pa, &right);
  /* Without movdqa xmm12, xmm11; psrldq xmm12, 15 the carry stays that of the
     beginning. */
  static const unsigned char use[] = {0x66, 0x41, 0x0f, 0xeb, 0xcc},
                             update[] = {0x66, 0x45, 0x0f, 0x6f, 0xe3, 0x66,
                                         0x41, 0x0f, 0x73, 0xdc, 0x0f};
  uint32_t updated = place_of(&right, 0, update, sizeof update);
  part = right;
  splice(updated, sizeof update, NULL, 0);
  REQUIRE(!takes(pa));
  /* The same operations, but the carry is that of this round before a sum uses
     it as that of the round before: movdqa xmm12, xmm11; psrldq xmm12, 15
     stand before por xmm1, xmm12. */
  part = right;
  const uint32_t used = place_of(&right, 0, use, sizeof use);
  updated = place_of(&right, used, update, sizeof update);
  memmove(part.code + used + sizeof update, part.code + used, updated - used);
  memcpy(part.code + used, update, sizeof update);
  REQUIRE(!takes(pa));
  release(pa);
  /* Graft a_src's code onto b_src: want0 (prev=1) matches (0), want1
     (prev=0) differs (non-ws vs c==42). */
  Program *pb = compile((const unsigned char *)b_src, sizeof b_src - 1, &e);
  REQUIRE(pb);
  part = right;
  REQUIRE(!takes(pb));
  release(pb);
}
int main(void) {
  for (unsigned k = 0; k < sizeof cases / sizeof *cases; k++)
    check(&cases[k]);
  stateful();
  state_grafts();
  alter(true);
  alter(false);
  grafts();
  before();
  REQUIRE(agreed == 2 && differed > 8);
  REQUIRE(traps > 100 && tried > 10000 && kept < tried / 250);
  printf("%u changes of the code, %u of them of no effect; %u traps\n", tried,
         kept, traps);
  return 0;
}
