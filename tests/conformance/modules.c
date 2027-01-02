/* Modules and generic functions. Expected values are worked out by hand and
   expected diagnostics come from the language documents. With `--emit PATH` it
   only writes the C of the shared program, which modules.cmake compiles and
   runs. */
#include "../ir_tables.h"
#include "backend/native/native.h"
#include "semantic/names.h"
#include <stdio.h>
#include <stdlib.h>
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s\n", __LINE__, #x);                   \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
typedef struct {
  const char *name, *text;
} File;
static Program *build(const File *f, unsigned n, Error *e) {
  static Source s[MODULES + 1];
  REQUIRE(n <= MODULES + 1);
  for (unsigned k = 0; k < n; k++)
    s[k] = (Source){f[k].name, (const unsigned char *)f[k].text,
                    strlen(f[k].text)};
  return compile_modules(s, n, e);
}
static void runs(int line, const File *f, unsigned n, uint64_t want) {
  Error e;
  uint64_t got = 0;
  Program *p = build(f, n, &e);
  if (!p || !validate(&p->ir) || !evaluate(p, &got, &e) || got != want) {
    fprintf(stderr, "line %d: E%03u %s in %u at %u, value %llu, want %llu\n",
            line, e.code, e.message ? e.message : "", e.source, e.at.start,
            (unsigned long long)got, (unsigned long long)want);
    exit(1);
  }
  release(p);
}
/* `at` is the text that the diagnostic starts at, in the source it names. */
static void refused(int line, const File *f, unsigned n, unsigned code,
                    unsigned source, const char *at) {
  Error e;
  Program *p = build(f, n, &e);
  const char *where = at ? strstr(f[source].text, at) : NULL;
  if (p || e.code != code || e.source != source ||
      (where && e.at.start != (unsigned)(where - f[source].text))) {
    fprintf(stderr, "line %d: got E%03u in %u at %u, want E%03u in %u\n", line,
            e.code, e.source, e.at.start, code, source);
    exit(1);
  }
}
#define RUNS(want, ...)                                                        \
  do {                                                                         \
    File f_[] = {__VA_ARGS__};                                                 \
    runs(__LINE__, f_, sizeof f_ / sizeof *f_, want);                          \
  } while (0)
#define REFUSED(code, source, at, ...)                                         \
  do {                                                                         \
    File f_[] = {__VA_ARGS__};                                                 \
    refused(__LINE__, f_, sizeof f_ / sizeof *f_, code, source, at);           \
  } while (0)
#define ROOT(text)                                                             \
  { NULL, text }

/* 12 + 5 + 42 + 10 + (6 + 3) + 1 + 7 + 4 */
static const File shared[] = {
    {NULL,
     "import shapes import util "
     "generic fn sum(xs){let mut s=0 let mut i=0 while i<len(xs){"
     "s=s+cast(u64,xs[i]) i=i+1} s} "
     "fn main()->u64{let p=shapes::P{x:3,y:4} let a=shapes::area(p) "
     "let b=shapes::add(2u8,3u8) let c=shapes::add(40,2) "
     "let d=util::twice(5) let xs=[1u16,2u16,3u16] let ys=[1u32,2u32] "
     "let e=sum(xs[..])+sum(ys[..]) "
     "let q=shapes::pick(p,shapes::P{x:1,y:1},false) "
     "let m=util::make(3) let h=util::fill(move(m)) let k=shapes::Kind::Two "
     "a+cast(u64,b)+c+d+e+q.x+h[0]+cast(u64,cast(u8,k))*2}"},
    {"shapes", "pub struct P{x:u64,y:u64} pub enum Kind:u8{One=1,Two=2} "
               "pub fn area(p:P)->u64{p.x*p.y} pub generic fn add(a,b){a+b} "
               "pub generic fn pick(a,b,on){if on{return a} b}"},
    {"util", "import shapes "
             "pub fn twice(n:u64)->u64{shapes::add(n,n)} "
             "pub fn make(n:u64)->own u64[]{let b=own(n) move(b)} "
             "pub fn fill(b:own u64[])->own u64[]{b[0]=7 move(b)}"},
};
enum { SHARED_VALUE = 12 + 5 + 42 + 10 + 9 + 1 + 7 + 4 };

static void language(void) {
  runs(__LINE__, shared, 3, SHARED_VALUE);
  /* The order of the other sources carries no meaning. */
  File swapped[] = {shared[0], shared[2], shared[1]};
  runs(__LINE__, swapped, 3, SHARED_VALUE);
  /* Ordinary names stay ordinary: none of these words is reserved. */
  RUNS(6, ROOT("fn main()->u64{let import=1 let pub=2 let generic=3 "
               "import+pub+generic}"));
  /* An owner moves into another module and back, and is released once. */
  RUNS(9,
       ROOT("import m fn main()->u64{let mut a=own(2) a[0]=4 "
            "let b=m::bump(move(a)) b[0]}"),
       {"m", "pub fn bump(b:own u64[])->own u64[]{b[0]=b[0]+5 move(b)}"});
  REFUSED(226, 0, "a[0]}",
          ROOT("import m fn main()->u64{let a=own(1) let n=m::eat(move(a)) "
               "a[0]}"),
          {"m", "pub fn eat(b:own u64[])->u64{len(b)}"});
  /* An exclusive loan across modules is as exclusive as within one. */
  REFUSED(
      223, 0, NULL,
      ROOT("import m fn main()->u64{let mut a=[1,2] m::two(a[..],a[..]) 0}"),
      {"m", "pub fn two(a:mut u64[],b:u64[]){a[0]=b[0]}"});
  RUNS(2,
       ROOT("import m fn main()->u64{let mut a=[1,2] "
            "m::two(a[..1],a[1..]) a[0]}"),
       {"m", "pub fn two(a:mut u64[],b:u64[]){a[0]=b[0]}"});
  /* The same name in two modules is two types. */
  REFUSED(208, 0, "b::P{",
          ROOT("import a import b fn main()->u64{a::get(b::P{x:1})}"),
          {"a", "pub struct P{x:u64} pub fn get(p:P)->u64{p.x}"},
          {"b", "pub struct P{x:u64}"});
  RUNS(3,
       ROOT("import a import b fn main()->u64{a::get(a::P{x:1})+"
            "b::get(b::P{x:2})}"),
       {"a", "pub struct P{x:u64} pub fn get(p:P)->u64{p.x}"},
       {"b", "pub struct P{x:u64} pub fn get(p:P)->u64{p.x}"});
  /* One module reached twice is one module with one identity. */
  RUNS(2, ROOT("import a import b fn main()->u64{a::f(b::g())}"),
       {"a", "import c pub fn f(p:c::P)->u64{p.x+1}"},
       {"b", "import c pub fn g()->c::P{c::P{x:1}}"},
       {"c", "pub struct P{x:u64}"});
  /* Open owned return values in a module after another module's functions. */
  RUNS(11,
       ROOT("import m struct Box{b:own u8[]} fn mk(x){move(x)} "
            "fn main()->u64{let a=Box{b:own(u8,4)} let c=mk(move(a)) "
            "m::f0()+len(c.b)}"),
       {"m", "pub fn f0()->u64{7}"});
  RUNS(11,
       ROOT("import m struct Box{b:own u8[]} fn mk(x){move(x)} "
            "fn main()->u64{let a=own(u8,4) let c=mk(move(a)) "
            "m::f0()+len(c)}"),
       {"m", "pub fn f0()->u64{7}"});
  static char sixty_four[2048];
  size_t pos = 0;
  for (unsigned k = 0; k < 64; k++)
    pos += (size_t)snprintf(sixty_four + pos, sizeof sixty_four - pos,
                            "pub fn f%u()->u64{%u} ", k, k);
  RUNS(4,
       ROOT("import m struct Box{b:own u8[]} fn mk(x){move(x)} "
            "fn main()->u64{let a=Box{b:own(u8,4)} let c=mk(move(a)) "
            "m::f0()+len(c.b)}"),
       {"m", sixty_four});
  RUNS(4,
       ROOT("import m struct Box{b:own u8[]} fn mk(x){move(x)} "
            "fn main()->u64{let a=own(u8,4) let c=mk(move(a)) "
            "m::f0()+len(c)}"),
       {"m", sixty_four});
  /* Generic returning an owning struct and disjoint loans across modules. */
  RUNS(9,
       ROOT("import m fn main()->u64{let a=m::Box{b:own(u8,4)} "
            "let c=m::id(move(a)) let mut d=[1,2] m::swap(d[..1],d[1..]) "
            "len(c.b)+d[0]+d[1]+2}"),
       {"m", "pub struct Box{b:own u8[]} pub generic fn id(x){move(x)} "
             "pub generic fn swap(a,b){let t=a[0] a[0]=b[0] b[0]=t}"});
}
static void visibility(void) {
  REFUSED(231, 0, "hid()", ROOT("import m fn main()->u64{m::hid()}"),
          {"m", "fn hid()->u64{1}"});
  REFUSED(231, 0, "H}", ROOT("import m fn main()->u64{sizeof(m::H)}"),
          {"m", "struct H{x:u64}"});
  REFUSED(233, 1, "H){", ROOT("import m fn main()->u64{0}"),
          {"m", "struct H{x:u64} pub struct P{h:H){"});
  REFUSED(233, 1, "f(h", ROOT("import m fn main()->u64{0}"),
          {"m", "struct H{x:u64} pub fn f(h:H)->u64{h.x}"});
  REFUSED(233, 1, "g()", ROOT("import m fn main()->u64{0}"),
          {"m", "struct H{x:u64} pub fn g()->H{H{x:1}}"});
  /* A generic of another module may not hand out its private types. */
  REFUSED(233, 0, "wrap(1)", ROOT("import m fn main()->u64{m::wrap(1)}"),
          {"m", "struct H{x:u64} pub generic fn wrap(a){H{x:a}}"});
  REFUSED(205, 0, "gone", ROOT("import m fn main()->u64{m::gone()}"),
          {"m", "pub fn f()->u64{1}"});
  REFUSED(202, 0, "Gone", ROOT("import m fn main()->u64{sizeof(m::Gone)}"),
          {"m", "pub fn f()->u64{1}"});
  /* A module's imports are not passed on. */
  REFUSED(234, 0, "b::", ROOT("import a fn main()->u64{b::f()}"),
          {"a", "import b pub fn g()->u64{b::f()}"},
          {"b", "pub fn f()->u64{1}"});
}
static void graph(void) {
  REFUSED(234, 0, "gone", ROOT("import gone fn main()->u64{0}"));
  REFUSED(236, 0, "m fn", ROOT("import m import m fn main()->u64{0}"),
          {"m", "pub fn f()->u64{1}"});
  REFUSED(235, 2, "a pub", ROOT("import a fn main()->u64{0}"),
          {"a", "import b pub fn f()->u64{1}"},
          {"b", "import a pub fn g()->u64{1}"});
  REFUSED(235, 1, "a pub", ROOT("import a fn main()->u64{0}"),
          {"a", "import a pub fn f()->u64{1}"});
  REFUSED(230, 1, "main", ROOT("import m fn main()->u64{0}"),
          {"m", "pub fn main()->u64{0}"});
  REFUSED(201, 0, NULL, ROOT("import m fn other()->u64{0}"),
          {"m", "pub fn f()->u64{1}"});
  REFUSED(238, 1, NULL, ROOT("fn main()->u64{0}"), {"m", "pub fn f()->u64{1}"});
  REFUSED(236, 2, NULL, ROOT("import m fn main()->u64{0}"),
          {"m", "pub fn f()->u64{1}"}, {"m", "pub fn g()->u64{1}"});
  REFUSED(236, 1, NULL, ROOT("fn main()->u64{0}"),
          {"root", "pub fn f()->u64{1}"});
  REFUSED(236, 1, NULL, ROOT("fn main()->u64{0}"),
          {"../m", "pub fn f()->u64{1}"});
  REFUSED(207, 0, "m{x", ROOT("import m struct m{x:u64} fn main()->u64{0}"),
          {"m", "pub fn f()->u64{1}"});
  /* source[0].name is ignored even when other sources are supplied. */
  REFUSED(234, 0, "m fn", {"m", "import m fn main()->u64{0}"},
          {"other", "pub fn f()->u64{1}"});
}
static void generics(void) {
  Error e;
  /* Three sets of types, however often each is asked for. */
  File once = ROOT("generic fn id(a){a} fn main()->u64{"
                   "let x=id(1)+id(2)+id(3) let y=id(4u8) let z=id(true) "
                   "let w=id(5u8) x+cast(u64,y)+cast(u64,w)}");
  Program *p = build(&once, 1, &e);
  REQUIRE(p && functions(p) == 4);
  release(p);
  runs(__LINE__, &once, 1, 15);
  /* Each instance keeps its own width: 200+100 is out of range only as u8. */
  RUNS(300, ROOT("generic fn add(a,b){a+b} fn main()->u64{"
                 "let y=add(200u16,100u16) let x=add(200u64,100u64) x}"));
  File narrow = ROOT("generic fn add(a,b){a+b} fn main()->u64{"
                     "cast(u64,add(200u8,100u8))}");
  p = build(&narrow, 1, &e);
  uint64_t v;
  REQUIRE(p && !evaluate(p, &v, &e) && e.code == 401);
  release(p);
  /* Annotated parameters stay annotated, and are not part of the identity. */
  RUNS(3, ROOT("generic fn f(a,b:u64){cast(u64,a)+b} fn main()->u64{"
               "f(1u8,1)+f(0u8,1)}"));
  /* One generic over another, and across modules. */
  RUNS(4,
       ROOT("import m generic fn four(a){m::two(a)+m::two(a)} "
            "fn main()->u64{four(2)}"),
       {"m", "pub generic fn one(a){a} pub generic fn two(a){one(a)*one(1)}"});
  /* Owners move into and out of an instance and are released once. */
  RUNS(3, ROOT("generic fn keep(b){move(b)} generic fn take(b){len(b)}"
               " fn main()->u64{let b=own(u8,3) let a=keep(move(b)) "
               "take(move(a))}"));
  REFUSED(226, 0, "a)}",
          ROOT("generic fn keep(b){let c=move(b) move(c)} fn main()->u64{"
               "let a=own(u8,1) let d=keep(move(a)) len(a)}"));
  REFUSED(232, 0, "a) a}",
          ROOT("generic fn id(a){a} fn f(a){id(a) a} "
               "fn main()->u64{f(1)}"));
  REFUSED(232, 0, "helper(a)}",
          ROOT("fn helper(x){x} generic fn wrap(a){helper(a)} "
               "fn main()->u64{wrap(1)}"));
  REFUSED(237, 0, "f(a:u64)", ROOT("generic fn f(a:u64){a} fn main()->u64{0}"));
  REFUSED(237, 0, "main", ROOT("generic fn main(a){a}"));
  REFUSED(206, 0, NULL, ROOT("generic fn id(a){a} fn main()->u64{id(1,2)}"));
  /* A body is checked for the types it is used with. */
  REFUSED(208, 0, NULL, ROOT("generic fn not_(a){!a} fn main()->u64{not_(1)}"));
  /* No instance can call itself: only earlier names are in reach. */
  REFUSED(205, 0, "f(a)}", ROOT("generic fn f(a){f(a)} fn main()->u64{f(1)}"));
  REFUSED(205, 0, "g(a)}",
          ROOT("generic fn f(a){g(a)} generic fn g(a){a} "
               "fn main()->u64{f(1)}"));
  /* The unused generic is not read, whatever its body says. */
  RUNS(0, ROOT("generic fn f(a){nonsense(a)} fn main()->u64{0}"));
}
/* `n` distinct instances of one generic of four parameters. */
static void instances(unsigned n, unsigned want) {
  static const char *const suffix[] = {"u8", "u16", "u32", "u64",
                                       "i8", "i16", "i32", "i64"};
  static char s[BYTES];
  size_t at = (size_t)snprintf(s, sizeof s, "generic fn f(a,b,c,d){0} ");
  unsigned made = 0, fns = 0;
  while (made < n) {
    at += (size_t)snprintf(s + at, sizeof s - at, "fn g%u(){", fns++);
    for (unsigned k = 0; k < 128 && made < n; k++, made++)
      at +=
          (size_t)snprintf(s + at, sizeof s - at, "let x%u=f(1%s,1%s,1%s,1%s)",
                           k, suffix[made % 8], suffix[made / 8 % 8],
                           suffix[made / 64 % 8], suffix[made / 512 % 8]);
    at += (size_t)snprintf(s + at, sizeof s - at, "} ");
  }
  snprintf(s + at, sizeof s - at, "fn main()->u64{0}");
  Error e;
  File f = ROOT(s);
  Program *p = build(&f, 1, &e);
  if (want) {
    REQUIRE(!p && e.code == want);
  } else {
    REQUIRE(p && functions(p) == n + fns + 1);
    release(p);
  }
}
/* `n` generics, each calling the one before it: their instances nest. */
static void nested(unsigned n, unsigned want) {
  static char s[BYTES];
  size_t at = (size_t)snprintf(s, sizeof s, "generic fn g0(a){a} ");
  for (unsigned k = 1; k < n; k++)
    at += (size_t)snprintf(s + at, sizeof s - at, "generic fn g%u(a){g%u(a)} ",
                           k, k - 1);
  snprintf(s + at, sizeof s - at, "fn main()->u64{g%u(7)}", n - 1);
  Error e;
  File f = ROOT(s);
  Program *p = build(&f, 1, &e);
  if (want)
    REQUIRE(!p && e.code == want);
  else {
    REQUIRE(p);
    release(p);
    runs(__LINE__, &f, 1, 7);
  }
}
/* A chain of `n` functions across two modules, each calling the one before. */
static void chain(unsigned n, unsigned want) {
  static char a[BYTES], root[BYTES];
  unsigned first = n / 2;
  size_t at = (size_t)snprintf(a, sizeof a, "pub fn f0()->u64{1} ");
  for (unsigned k = 1; k < first; k++)
    at += (size_t)snprintf(a + at, sizeof a - at, "pub fn f%u()->u64{f%u()} ",
                           k, k - 1);
  at = (size_t)snprintf(root, sizeof root, "import a fn g%u()->u64{a::f%u()} ",
                        first, first - 1);
  for (unsigned k = first + 1; k < n - 1; k++)
    at += (size_t)snprintf(root + at, sizeof root - at, "fn g%u()->u64{g%u()} ",
                           k, k - 1);
  snprintf(root + at, sizeof root - at, "fn main()->u64{g%u()}", n - 2);
  File f[] = {ROOT(root), {"a", a}};
  if (want)
    refused(__LINE__, f, 2, want, 0, NULL);
  else
    runs(__LINE__, f, 2, 1);
}
/* A root that imports `n - 1` modules, and some of the library or none. */
static void many(unsigned n, const char *library, unsigned want) {
  static char names[MODULES + 1][16], texts[MODULES + 1][64], root[8192];
  static File f[MODULES + 1];
  size_t at = (size_t)snprintf(root, sizeof root, "%s", library);
  for (unsigned k = 1; k < n; k++) {
    snprintf(names[k], sizeof names[k], "m%u", k);
    snprintf(texts[k], sizeof texts[k], "pub fn f()->u64{%u}", k);
    f[k] = (File){names[k], texts[k]};
    at += (size_t)snprintf(root + at, sizeof root - at, "import m%u ", k);
  }
  snprintf(root + at, sizeof root - at, "fn main()->u64{m%u::f()}", n - 1);
  f[0] = (File)ROOT(root);
  if (want) {
    Error e;
    REQUIRE(!build(f, n, &e) && e.code == want);
  } else
    runs(__LINE__, f, n, n - 1);
}
/* Modules of the library count when they are imported, each once. */
static void library_limit(void) {
  static const char all[] =
      "import std::text import std::io import std::fs import std::args "
      "import std::net import std::http import std::json import std::netx "
      "import std::web import std::core import std::console import std::model "
      "import std::site import std::serve import std::encoding "
      "import std::crypto import std::client import std::store "
      "import std::random import std::time import std::config ";
  many(MODULES - 1, "import std::text ", 0);
  many(MODULES, "import std::text ", 2);
  many(MODULES - STANDARD_MODULES + 1, all, 2);
  char last[sizeof all + 16];
  snprintf(last, sizeof last, "%spub fn f(){7}", all);
  const File f[] = {ROOT("import m import std::args fn main(){m::f()}"),
                    {"m", last}};
  uint64_t v;
  Error e;
  Program *p = build(f, 2, &e);
  if (!p)
    fprintf(stderr, "all standard modules: E%03u %s in %u at %u\n",
            e.code, e.message, e.source, e.at.start);
  REQUIRE(p && p->ir.nm == 2 + STANDARD_MODULES);
  REQUIRE(!evaluate(p, &v, &e) && e.code == 15);
  release(p);
}
/* `GENERICS` and `GENERICS + 1` declarations across modules. */
static void generic_limit(void) {
  static char names[17][16], body[2048], root[512];
  static File f[17];
  size_t pos = 0;
  for (unsigned k = 0; k < 64; k++)
    pos += (size_t)snprintf(body + pos, sizeof body - pos,
                            "generic fn g%u(a){a} ", k);
  size_t at = 0;
  for (unsigned k = 1; k <= 16; k++) {
    snprintf(names[k], sizeof names[k], "m%u", k);
    f[k] = (File){names[k], body};
    at += (size_t)snprintf(root + at, sizeof root - at, "import m%u ", k);
  }
  snprintf(root + at, sizeof root - at, "fn main()->u64{0}");
  f[0] = (File)ROOT(root);
  Error e;
  Program *p = build(f, 17, &e);
  REQUIRE(p);
  release(p);
  snprintf(root + at, sizeof root - at,
           "generic fn extra(a){a} fn main()->u64{0}");
  f[0] = (File)ROOT(root);
  REQUIRE(!build(f, 17, &e) && e.code == 2);
}
/* `PROGRAM_FUNCS` and `PROGRAM_FUNCS + 1` via 127 modules + specializations. */
static void program_func_limit(void) {
  static char names[MODULES][16], body[1600], root[4096];
  static File f[MODULES];
  size_t pos = 0;
  for (unsigned k = 0; k < 64; k++)
    pos += (size_t)snprintf(body + pos, sizeof body - pos,
                            "pub fn f%u()->u64{0} ", k);
  size_t at = 0;
  for (unsigned k = 1; k < MODULES; k++) {
    snprintf(names[k], sizeof names[k], "m%u", k);
    f[k] = (File){names[k], body};
    at += (size_t)snprintf(root + at, sizeof root - at, "import m%u ", k);
  }
  at += (size_t)snprintf(root + at, sizeof root - at, "generic fn g(a){a} ");
  for (unsigned k = 0; k < 64 - 2; k++)
    at += (size_t)snprintf(root + at, sizeof root - at, "fn r%u()->u64{0} ", k);
  snprintf(root + at, sizeof root - at, "fn main()->u64{g(1)}");
  f[0] = (File)ROOT(root);
  Error e;
  Program *p = build(f, MODULES, &e);
  REQUIRE(p && functions(p) == PROGRAM_FUNCS);
  release(p);
  snprintf(root + at, sizeof root - at,
           "fn main()->u64{g(1)+cast(u64,g(1u8))}");
  f[0] = (File)ROOT(root);
  REQUIRE(!build(f, MODULES, &e) && e.code == 2);
}
/* Both sides of `NAMES` (16-bit symbol identity table). */
static void name_limit(void) {
  static unsigned char spell[NAMES + 1][8];
  Names table = {0};
  unsigned id = 0;
  bool full = false;
  for (unsigned k = 0; k < NAMES; k++) {
    int n = snprintf((char *)spell[k], sizeof spell[k], "n%u", k);
    REQUIRE(intern(&table, spell[k], (unsigned)n, &id, &full) && id == k &&
            !full);
  }
  REQUIRE(intern(&table, spell[0], 2, &id, &full) && id == 0 && !full);
  int n = snprintf((char *)spell[NAMES], sizeof spell[NAMES], "n%u", NAMES);
  REQUIRE(!intern(&table, spell[NAMES], (unsigned)n, &id, &full) && full);
  forget_names(&table);
}
/* Both sides of validator program totals: OPS, BLOCKS and SLOTS. */
static void program_totals(void) {
  IR r = {0};
  /* PROGRAM_OPS = 512 * 2048 */
  unsigned fns = PROGRAM_OPS / 2048;
  ir_blank(&r, PROGRAM_OPS, fns, fns, 0, 0);
  r.nf = fns;
  r.count = PROGRAM_OPS;
  r.nb = fns;
  r.bytes = 16;
  r.terms = 1;
  r.main_id = fns - 1;
  for (unsigned k = 0; k < fns; k++) {
    unsigned first = k * 2048;
    r.f[k] = (Function){.name = {0, 1},
                        .first = first,
                        .end = first + 2048,
                        .block = k,
                        .block_end = k + 1,
                        .symbol = (uint16_t)(k + 1),
                        .returns = U64};
    r.blocks[k] = (Block){.at = {0, 1},
                          .first = first,
                          .end = first + 2048,
                          .term = RETURN,
                          .value = first};
    for (unsigned j = 0; j < 2048; j++)
      r.ins[first + j] = (Inst){.at = {0, 1}, .op = CONSTANT, .type = U64};
  }
  REQUIRE(validate(&r));
  r.count = PROGRAM_OPS + 1;
  REQUIRE(!validate(&r));
  /* PROGRAM_BLOCKS = 512 * 1024 */
  fns = PROGRAM_BLOCKS / BLOCKS;
  ir_blank(&r, fns, fns, PROGRAM_BLOCKS, 0, 0);
  r.nf = fns;
  r.count = fns;
  r.nb = PROGRAM_BLOCKS;
  r.bytes = 16;
  r.terms = 1;
  r.main_id = fns - 1;
  for (unsigned k = 0; k < fns; k++) {
    unsigned bf = k * BLOCKS;
    r.f[k] = (Function){.name = {0, 1},
                        .first = k,
                        .end = k + 1,
                        .block = bf,
                        .block_end = bf + BLOCKS,
                        .symbol = (uint16_t)(k + 1),
                        .returns = U64};
    r.ins[k] = (Inst){.at = {0, 1}, .op = CONSTANT, .type = U64};
    r.blocks[bf] = (Block){
        .at = {0, 1}, .first = k, .end = k + 1, .term = JUMP, .to = bf + 1};
    for (unsigned j = 1; j < BLOCKS - 1; j++)
      r.blocks[bf + j] = (Block){.at = {0, 1},
                                 .first = k + 1,
                                 .end = k + 1,
                                 .term = JUMP,
                                 .to = bf + j + 1};
    r.blocks[bf + BLOCKS - 1] = (Block){
        .at = {0, 1}, .first = k + 1, .end = k + 1, .term = RETURN, .value = k};
  }
  REQUIRE(validate(&r));
  r.nb = PROGRAM_BLOCKS + 1;
  REQUIRE(!validate(&r));
  /* PROGRAM_SLOTS = 64 * 4096 */
  fns = PROGRAM_SLOTS / SLOTS;
  ir_blank(&r, fns, fns, fns, PROGRAM_SLOTS, 0);
  r.nf = fns;
  r.count = fns;
  r.nb = fns;
  r.ns = PROGRAM_SLOTS;
  r.bytes = 16;
  r.terms = 1;
  r.main_id = fns - 1;
  memset(r.slots, U64, PROGRAM_SLOTS);
  for (unsigned k = 0; k < fns; k++) {
    r.f[k] = (Function){.name = {0, 1},
                        .first = k,
                        .end = k + 1,
                        .block = k,
                        .block_end = k + 1,
                        .slot = k * SLOTS,
                        .slot_end = (k + 1) * SLOTS,
                        .symbol = (uint16_t)(k + 1),
                        .returns = U64};
    r.ins[k] = (Inst){.at = {0, 1}, .op = CONSTANT, .type = U64};
    r.blocks[k] = (Block){
        .at = {0, 1}, .first = k, .end = k + 1, .term = RETURN, .value = k};
  }
  REQUIRE(validate(&r));
  r.ns = PROGRAM_SLOTS + 1;
  REQUIRE(!validate(&r));
  /* SPECIALIZATIONS and SPECIALIZATIONS + 1 enforced by validator directly. */
  fns = SPECIALIZATIONS + 2;
  ir_blank(&r, fns, fns, fns, 0, 0);
  r.nf = r.count = r.nb = fns;
  r.bytes = 16;
  r.terms = 1;
  r.main_id = fns - 1;
  for (unsigned k = 0; k < fns; k++) {
    r.f[k] = (Function){.name = {0, 1},
                        .first = k,
                        .end = k + 1,
                        .block = k,
                        .block_end = k + 1,
                        .symbol = (uint16_t)(k + 1),
                        .returns = U64,
                        .specialized = k < SPECIALIZATIONS};
    r.ins[k] = (Inst){.at = {0, 1}, .op = CONSTANT, .type = U64};
    r.blocks[k] = (Block){
        .at = {0, 1}, .first = k, .end = k + 1, .term = RETURN, .value = k};
  }
  REQUIRE(validate(&r));
  r.f[SPECIALIZATIONS].specialized = true;
  REQUIRE(!validate(&r));
  ir_discard(&r);
}
static void limits(void) {
  Error e;
  REQUIRE(!compile_modules(NULL, 0, &e) && e.code == 2);
  instances(SPECIALIZATIONS, 0);
  instances(SPECIALIZATIONS + 1, 2);
  nested(NEST, 0);
  nested(NEST + 1, 2);
  chain(CALL_DEPTH, 0);
  chain(CALL_DEPTH + 1, 301);
  many(MODULES, "", 0);
  many(MODULES + 1, "", 2);
  library_limit();
  generic_limit();
  program_func_limit();
  name_limit();
  program_totals();
}
static void write_c(const Program *p, FILE *out) {
  rewind(out);
  REQUIRE(emit_c(p, out) && !fflush(out));
}
static void deterministic(void) {
  Error e;
  File swapped[] = {shared[0], shared[2], shared[1]};
  Program *a = build(shared, 3, &e), *b = build(shared, 3, &e),
          *c = build(swapped, 3, &e);
  FILE *x = tmpfile(), *y = tmpfile(), *z = tmpfile();
  REQUIRE(a && b && c && x && y && z);
  write_c(a, x);
  write_c(b, y);
  write_c(c, z);
  rewind(x);
  rewind(y);
  rewind(z);
  int ch;
  do {
    ch = fgetc(x);
    REQUIRE(ch == fgetc(y) && ch == fgetc(z));
  } while (ch != EOF);
  fclose(x);
  fclose(y);
  fclose(z);
  release(a);
  release(b);
  release(c);
}
static unsigned find(const IR *r, unsigned op, unsigned nth) {
  for (unsigned j = 0; j < r->count; j++)
    if (r->ins[j].op == op && !nth--)
      return j;
  fputs("missing instruction\n", stderr);
  exit(1);
}
#define BAD(field, val)                                                        \
  do {                                                                         \
    ir_copy(&bad, good);                                                       \
    bad.field = (val);                                                         \
    if (validate(&bad)) {                                                      \
      fprintf(stderr, "accepted mutation at line %d\n", __LINE__);             \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
/* Two modules and a root: c is imported by a and b but not by the root. */
static void malformed_ir(void) {
  File f[] = {
      ROOT("import a import b struct R{x:u64} fn own_()->u64{R{x:1}.x} "
           "fn main()->u64{a::f(1)+b::g(2u8)+own_()}"),
      {"a", "import c pub generic fn f(x){cast(u64,x)+c::h()}"},
      {"b", "import c pub struct S{y:u64} fn hid()->u64{S{y:1}.y} "
            "pub fn g(x:u8)->u64{cast(u64,x)+c::h()+hid()}"},
      {"c", "pub fn h()->u64{1} pub generic fn k(x){x} "
            "fn use_()->u64{k(1)+cast(u64,k(1u8))}"},
  };
  Error e;
  Program *p = build(f, 4, &e);
  REQUIRE(p);
  const IR *good = &p->ir;
  REQUIRE(validate(good) && good->nm == 4);
  static IR bad;
  /* Numbered from the root's imports: c, a, b, root. */
  unsigned root = 3, b = 2;
  REQUIRE(good->f[good->main_id].module == root);
  unsigned hid = 0, one = 0, other = 0;
  for (unsigned k = 0; k < good->nf; k++) {
    const Function *g = &good->f[k];
    if (g->module == b && !g->shared)
      hid = k;
    if (g->specialized && g->module == 0) {
      if (!one)
        one = k + 1;
      else
        other = k;
    }
  }
  REQUIRE(one && other && hid);
  one--;
  unsigned call = good->f[good->main_id].first;
  while (good->ins[call].op != CALL)
    call++;
  /* A private function of another module, and a module not imported. */
  BAD(f[good->ins[call].target].shared, false);
  BAD(mod[root].imports[0],
      good->mod[root].imports[0] &
          ~(UINT64_C(1) << good->f[good->ins[call].target].module));
  /* An import of itself or of a later module. */
  BAD(mod[1].imports[0], good->mod[1].imports[0] | UINT64_C(1) << 1);
  BAD(mod[0].imports[0], UINT64_C(1) << 3);
  BAD(mod[1].imports[1], 1);
  /* The table itself. */
  BAD(nm, 0);
  BAD(nm, 3);
  BAD(nm, MODULES + 1);
  BAD(mod[root].bytes, good->bytes + 1);
  BAD(mod[0].bytes, BYTES + 1);
  BAD(mod[0].bytes, 1); /* its spans no longer fit */
  BAD(f[0].module, 4);
  BAD(f[0].module, 1);
  BAD(types[0].module, 4);
  BAD(main_id, 0);
  /* One name, one thing: instances differ in type and are all instances. */
  BAD(f[one].specialized, false);
  BAD(f[other].specialized, false);
  BAD(f[other].shared, !good->f[other].shared);
  BAD(f[hid].symbol, good->f[hid + 1].symbol);
  ir_copy(&bad, good);
  unsigned from_t = bad.ins[bad.f[other].first].type,
           to_t = bad.ins[bad.f[one].first].type;
  bad.f[other].symbol = bad.f[one].symbol;
  bad.ins[bad.f[other].first].type = (unsigned char)to_t;
  bad.f[other].returns = (unsigned char)to_t;
  for (unsigned j = 0; j < bad.count; j++)
    if (bad.ins[j].op == CALL && bad.ins[j].target == other) {
      bad.ins[j].type = (unsigned char)to_t;
      for (unsigned a = 0; a < bad.ins[j].n; a++) {
        unsigned r = bad.ins[j].arg[a];
        if (bad.ins[r].op == CONSTANT && bad.ins[r].type == from_t)
          bad.ins[r].type = (unsigned char)to_t;
      }
      for (unsigned u = j + 1; u < bad.count; u++)
        if (bad.ins[u].op == CAST && bad.ins[u].arg[0] == j)
          bad.ins[u].elem = (unsigned char)to_t;
    }
  REQUIRE(!validate(&bad));
  /* Counts past the room of their tables. */
  BAD(nf, good->cap.f + 1);
  BAD(count, good->cap.ins + 1);
  BAD(nb, good->cap.blocks + 1);
  BAD(ns, good->cap.slots + 1);
  BAD(noperands, good->cap.operands + 1);
  BAD(cap.f, good->nf - 1);
  BAD(cap.ins, good->count - 1);
  BAD(cap.blocks, good->nb - 1);
  BAD(count, PROGRAM_OPS + 1);
  BAD(nf, PROGRAM_FUNCS + 1);
  BAD(nb, PROGRAM_BLOCKS + 1);
  BAD(ns, PROGRAM_SLOTS + 1);
  BAD(noperands, PROGRAM_OPERANDS + 1);
  BAD(ins[find(good, CALL, 0)].target, good->nf);
  BAD(ins[find(good, CALL, 0)].target, UINT32_MAX);
  BAD(blocks[0].value, UINT32_MAX);
  BAD(ins[call].arg[0], UINT32_MAX);
  ir_discard(&bad);
  release(p);
}
static void scalability(void) {
  static const unsigned counts[] = {63,  64,  65,  127, 128, 129,  255,  256,
                                    257, 511, 512, 513, 1000, 2000, 4000, 8192};
  char *buf = malloc(BYTES + 16);
  REQUIRE(buf);
  const unsigned char ed_c = EDITION_CLASSIC, ed_m = EDITION_2026;
  const Dialect dc = {&ed_c, 0}, dm = {&ed_m, 0};
  const char *tgt =
#ifdef __APPLE__
#ifdef __aarch64__
      "aarch64-macos";
#else
      "x86_64-macos";
#endif
#else
      "x86_64-linux";
#endif
  for (size_t i = 0; i < sizeof counts / sizeof *counts; i++) {
    const unsigned count = counts[i];
    size_t n = 0;
    for (unsigned k = 0; k < count - 1; k++)
      n += (size_t)snprintf(buf + n, BYTES - n, "%sfn f%u()->u64{%u} ",
                            (k & 1) ? "pub " : "", k, k & 63);
    n += (size_t)snprintf(buf + n, BYTES - n, "fn main()->u64{f%u()+f0()}",
                          count - 2);
    REQUIRE(n <= BYTES);
    Source src = {NULL, (const unsigned char *)buf, n};
    Error e = {0};
    Program *p = compile_as(&src, 1, &dc, &e);
    REQUIRE(p && functions(p) == count && validate(&p->ir));
    uint64_t got = 0;
    REQUIRE(evaluate(p, &got, &e) && got == ((count - 2) & 63));
    if (count == 2000) {
      Object o = {0};
      REQUIRE(emit_native(p, find_target(tgt), &o, &e) && o.size > 0);
      free_object(&o);
    }
    release(p);
  }
  /* Classic 8193 fails cleanly with program function limit (E002). */
  size_t n = 0;
  for (unsigned k = 0; k < PROGRAM_FUNCS; k++)
    n += (size_t)snprintf(buf + n, BYTES - n, "fn f%u()->u64{1} ", k);
  n += (size_t)snprintf(buf + n, BYTES - n, "fn main()->u64{0}");
  Source s8193 = {NULL, (const unsigned char *)buf, n};
  Error e = {0};
  REQUIRE(!compile_as(&s8193, 1, &dc, &e) && e.code == 2);
  /* Duplicate symbol near capacity (8191 functions + duplicate). */
  n = 0;
  for (unsigned k = 0; k < PROGRAM_FUNCS - 2; k++)
    n += (size_t)snprintf(buf + n, BYTES - n, "fn f%u()->u64{1} ", k);
  n += (size_t)snprintf(buf + n, BYTES - n,
                        "fn f0()->u64{2} fn main()->u64{0}");
  Source sdup = {NULL, (const unsigned char *)buf, n};
  REQUIRE(!compile_as(&sdup, 1, &dc, &e) && e.code == 207);
  /* 2026 edition at 65, 257, 2000, and unnamed tests past 256 + duplicate. */
  static const unsigned mcounts[] = {65, 257, 2000};
  for (size_t i = 0; i < 3; i++) {
    n = 0;
    for (unsigned k = 0; k < mcounts[i] - 1; k++)
      n += (size_t)snprintf(buf + n, BYTES - n,
                            "def f%u()->UInt\n  %u\nend\n", k, k & 15);
    n += (size_t)snprintf(buf + n, BYTES - n, "f%u() + 1\n", mcounts[i] - 2);
    Source ms = {NULL, (const unsigned char *)buf, n};
    Program *p = compile_as(&ms, 1, &dm, &e);
    REQUIRE(p && functions(p) == mcounts[i]);
    uint64_t got = 0;
    REQUIRE(evaluate(p, &got, &e) && got == ((mcounts[i] - 2) & 15) + 1);
    release(p);
  }
  n = 0;
  for (unsigned k = 0; k < 260; k++)
    n += (size_t)snprintf(buf + n, BYTES - n,
                          "test \"t%u\"\n  assert %uu64==%u\nend\n", k, k, k);
  Source ts = {NULL, (const unsigned char *)buf, n};
  const Dialect dtest = {&ed_m, 260};
  Program *tp = compile_as(&ts, 1, &dtest, &e);
  REQUIRE(tp && validate(&tp->ir));
  unsigned rfn = 0, rmod = modules(tp) - 1;
  for (unsigned i = 0; i < functions(tp); i++)
    rfn += tp->ir.f[i].module == rmod;
  REQUIRE(rfn == 260);
  uint64_t tv = 99;
  REQUIRE(evaluate(tp, &tv, &e) && tv == 0);
  release(tp);
  n += (size_t)snprintf(buf + n, BYTES - n, "test \"t259\"\n  assert 1u64==1\nend\n");
  Source tdup = {NULL, (const unsigned char *)buf, n};
  REQUIRE(!compile_as(&tdup, 1, &dtest, &e) && e.code == 207);
  /* Generic visibility beyond ordinals 64 & 256, including contextual rewind. */
  n = 0;
  for (unsigned k = 0; k < 260; k++)
    n += (size_t)snprintf(buf + n, BYTES - n, "fn d%u(a:u64)->u64{a+%u} ", k,
                          k == 69 ? 7 : k == 258 ? 9 : 1);
  n += (size_t)snprintf(
      buf + n, BYTES - n,
      "generic fn g(x){d69(cast(u64,x))+d258(cast(u64,x)&15)} "
      "fn main()->u64{let v:u8=4 g(v)}");
  Source sgen = {NULL, (const unsigned char *)buf, n};
  Program *gp = compile_as(&sgen, 1, &dc, &e);
  REQUIRE(gp && validate(&gp->ir));
  uint64_t gv = 0;
  REQUIRE(evaluate(gp, &gv, &e) && gv == (4 + 7) + ((4 & 15) + 9));
  release(gp);
  n = 0;
  for (unsigned k = 0; k < 258; k++)
    n += (size_t)snprintf(buf + n, BYTES - n, "fn c%u()->u64{1} ", k);
  n += (size_t)snprintf(
      buf + n, BYTES - n,
      "fn open(x){x} generic fn gb(x){open(1)+cast(u64,x)} "
      "fn fix()->u64{open(2)} fn main()->u64{gb(3)}");
  Source su = {NULL, (const unsigned char *)buf, n};
  REQUIRE(!compile_as(&su, 1, &dc, &e) && e.code == 232);
  /* Source size boundaries around 64 KiB and 1 MiB, plus move() > 64 KiB. */
  static const size_t sizes[] = {65535, 65536, 65537, BYTES - 1, BYTES};
  for (size_t i = 0; i < sizeof sizes / sizeof *sizes; i++) {
    memset(buf, ' ', sizes[i]);
    memcpy(buf + sizes[i] - 18, "fn main()->u64{42}", 18);
    Source bs = {NULL, (const unsigned char *)buf, sizes[i]};
    Program *bp = compile_as(&bs, 1, &dc, &e);
    REQUIRE(bp && validate(&bp->ir));
    release(bp);
  }
  memset(buf, ' ', BYTES + 1);
  memcpy(buf, "fn main()->u64{42}", 18);
  Source bo = {NULL, (const unsigned char *)buf, BYTES + 1};
  REQUIRE(!compile_as(&bo, 1, &dc, &e) && e.code == 1);
  memset(buf, ' ', 70000);
  const char *mv = "fn main()->u64{let a=own(4) let b=move(a) len(a)}";
  memcpy(buf + 66000, mv, strlen(mv));
  Source smv = {NULL, (const unsigned char *)buf, 66000 + strlen(mv)};
  REQUIRE(!compile_as(&smv, 1, &dc, &e) && e.code && e.at.start > 66000);
  char *mbuf = malloc(BYTES);
  REQUIRE(mbuf);
  size_t mn = 0;
  for (unsigned k = 0; k < 4000; k++)
    mn += (size_t)snprintf(mbuf + mn, BYTES - mn, "pub fn m%u()->u64{1} ", k);
  mn += (size_t)snprintf(mbuf + mn, BYTES - mn, "pub generic fn gs(x){x}");
  for (unsigned extra = 0; extra < 2; extra++) {
    n = (size_t)snprintf(buf, BYTES, "import m ");
    for (unsigned k = 0; k < 4187 + extra; k++)
      n += (size_t)snprintf(buf + n, BYTES - n, "fn r%u()->u64{1} ", k);
    n += (size_t)snprintf(
        buf + n, BYTES - n,
        "generic fn lg(x){m::gs(x)} "
        "fn main()->u64{m::m0()+lg(1)+cast(u64,lg(1u8))}");
    Source imp[2] = {{NULL, (const unsigned char *)buf, n},
                     {"m", (const unsigned char *)mbuf, mn}};
    const Dialect d2 = {NULL, 0};
    Program *ip = compile_as(imp, 2, &d2, &e);
    if (!extra) {
      REQUIRE(ip && functions(ip) == PROGRAM_FUNCS && validate(&ip->ir));
      release(ip);
    } else {
      REQUIRE(!ip && e.code == 2);
    }
  }
  free(mbuf);
  free(buf);
}
int main(int argc, char **argv) {
  if (argc == 3 && !strcmp(argv[1], "--emit")) {
    Error e;
    Program *p = build(shared, 3, &e);
    FILE *out = fopen(argv[2], "w");
    REQUIRE(p && out && emit_c(p, out) && !fclose(out));
    printf("%u\n", (unsigned)SHARED_VALUE);
    release(p);
    return 0;
  }
  language();
  visibility();
  graph();
  generics();
  limits();
  scalability();
  deterministic();
  malformed_ir();
  puts("modules passed");
  return 0;
}
