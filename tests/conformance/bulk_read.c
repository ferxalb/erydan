/* The operations that only read many bytes, FIND_BYTE to FIND_PAIR, as the
   native backend writes them for x86-64.
   No sequence may ask the processor what it is. The witness gets each of them
   with every bit changed, and cut at every byte. On x86-64 with Linux or macOS
   the processor runs them between pages without access, for every length up to
   200 at every place of 16, and around the lengths where a loop begins or a
   counter is full, against loops written here. Then the functions of std::text
   above them, in the interpreter and through the witness. What they give in a
   whole program is compared by tests/fixtures/bulk_read.ery. */
#define _GNU_SOURCE
#include "../ir_tables.h"
#include "../native_host.h"
#include "backend/check/witness.h"
#include "backend/native/native.h"
#include "once.h"
#include <stdio.h>
#include <stdlib.h>
#if RUNS_NATIVE
#include <sys/mman.h>
#endif
static const char *now = "";
static unsigned accepted, refused;
static unsigned long ran;
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s, %s\n", __LINE__, #x, now);          \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
static Program *build(const char *source) {
  Error e;
  Program *p = compile((const unsigned char *)source, strlen(source), &e);
  if (!p)
    fprintf(stderr, "E%u %u %u: %s\n", e.code, e.at.start, e.at.end, source);
  REQUIRE(p);
  return p;
}
enum { FIND, COUNT, EQUAL, PREFIX, WORDS, PAIR, READERS, MOST = 512 };
typedef struct {
  const char *name, *source;
  EventKind kind;
  size_t size;
  unsigned char code[MOST];
} Reader;
#define SCAN(call)                                                             \
  "import std::text fn f(a:u8[],t:u8,from:u64)->u64{" call "} "                \
  "fn main()->u64{f(b\"xay\",'a',0)}"
#define COMPARE(call)                                                          \
  "import std::text fn f(a:u8[],b:u8[])->u64{if " call "{return 1} 0} "        \
  "fn main()->u64{f(b\"ab\",b\"a\")}"
static Reader readers[READERS] = {
    {"find", SCAN("text::find_byte(a,t,from).index"), E_FIND, 0, {0}},
    {"count", SCAN("text::count_byte(a,t,from)"), E_COUNT, 0, {0}},
    {"equal", COMPARE("text::equals(a,b)"), E_EQ, 0, {0}},
    {"prefix", COMPARE("text::starts_with(a,b)"), E_PREFIX, 0, {0}},
    {"words", SCAN("text::count_words(a,t,from)"), E_WORDS, 0, {0}},
    {"pair", SCAN("text::find_pair(a,t,t,from).index"), E_PAIR, 0, {0}},
};
/* The first function that has the sequence: the claim as it was made, and then
   with one bit of the sequence changed. */
typedef struct {
  const IR *ir;
  Reader *reader;
} Taken;
static void take(void *context, unsigned function, Claim *made) {
  const Taken *t = context;
  Reader *r = t->reader;
  static unsigned char code[4096];
  EventKind kind = E_REFUSED;
  uint32_t at = 0;
  while (at < made->size &&
         !(bulk_read_at(made->code + at, made->size - at, &kind) &&
           kind == r->kind))
    at++;
  if (r->size || at == made->size)
    return;
  r->size = bulk_read_at(made->code + at, made->size - at, &kind);
  REQUIRE(r->size <= MOST && made->size <= sizeof code);
  memcpy(r->code, made->code + at, r->size);
  memcpy(code, made->code, made->size);
  Claim claim = *made;
  claim.code = code;
  Layout layout;
  layout_all(t->ir, &layout);
  Witness *w = witness_open(t->ir, &layout);
  REQUIRE(w);
  REQUIRE(witness_function(w, function, &claim));
  accepted++;
  /* Nor may it stand for the other one that takes the same: a search is no
     count, and a comparison of the whole none of a beginning. */
  IR another = {0};
  ir_copy(&another, t->ir);
  static const unsigned char own[READERS] = {FIND_BYTE,   COUNT_BYTE,
                                             EQUAL_BYTES, PREFIX_BYTES,
                                             COUNT_WORDS, FIND_PAIR},
                             other[READERS] = {COUNT_BYTE,   FIND_BYTE,
                                               PREFIX_BYTES, EQUAL_BYTES,
                                               COUNT_BYTE,   FIND_BYTE};
  for (unsigned n = 0; n < another.count; n++)
    if (another.ins[n].op == own[r - readers])
      another.ins[n].op = other[r - readers];
  Witness *swapped = witness_open(&another, &layout);
  REQUIRE(swapped && !witness_function(swapped, function, &claim));
  /* A pair is two bytes, which no other scan is given. */
  REQUIRE(!strcmp(witness_reason(swapped),
                  r->kind == E_PAIR ? "a byte scan has wrong operands"
                                    : "bytes are not scanned as they must be"));
  refused++;
  witness_close(swapped);
  ir_discard(&another);
  for (size_t k = 0; k < r->size; k++)
    for (unsigned bit = 0; bit < 8; bit++) {
      code[at + k] ^= (unsigned char)(1u << bit);
      REQUIRE(!witness_function(w, function, &claim));
      code[at + k] ^= (unsigned char)(1u << bit);
      refused++;
    }
  REQUIRE(witness_function(w, function, &claim));
  accepted++;
  witness_close(w);
}
static void sequences(void) {
  for (unsigned k = 0; k < READERS; k++) {
    Reader *r = &readers[k];
    now = r->name;
    Program *p = build(r->source);
    Taken t = {&p->ir, r};
    Observer o = {.context = &t, .claimed = take};
    Object object;
    Error e;
    REQUIRE(emit_observed(p, find_target("x86_64-linux"), &object, &e, &o));
    REQUIRE(r->size);
    free_object(&object);
    release(p);
    EventKind kind;
    for (size_t n = 0; n < r->size; n++) {
      unsigned char *part = malloc(n + !n);
      REQUIRE(part);
      memcpy(part, r->code, n);
      REQUIRE(!bulk_read_at(part, n, &kind));
      free(part);
    }
  }
}
/* Under a hypervisor the question what the processor is leaves the guest, and a
   program asks for each line of a buffer once. No sequence may have it, nor
   need an answer: an instruction of AVX would begin with 0xc4 or 0xc5 and end
   with this one. */
static void asks_nothing(void) {
  static const struct {
    unsigned char bytes[3], n;
  } asks[] = {{{0x0f, 0xa2, 0}, 2},     /* cpuid */
              {{0x0f, 0x01, 0xd0}, 3},  /* xgetbv */
              {{0xc5, 0xf8, 0x77}, 3}}; /* vzeroupper */
  for (unsigned k = 0; k < READERS; k++)
    for (size_t at = 0; at < readers[k].size; at++)
      for (unsigned a = 0; a < sizeof asks / sizeof *asks; a++) {
        now = readers[k].name;
        REQUIRE(at + asks[a].n > readers[k].size ||
                memcmp(readers[k].code + at, asks[a].bytes, asks[a].n));
      }
}
#if RUNS_NATIVE
enum { PAGE = 4096, ROOM = 5 * PAGE, PAGES = 14 };
typedef uint64_t Scan(const unsigned char *, uint64_t, uint64_t, uint64_t);
typedef uint64_t Compare(const unsigned char *, uint64_t, const unsigned char *,
                         uint64_t);
static Scan *find, *count, *words, *pair;
static Compare *equal, *prefix;
static unsigned char *mapped, *a_page, *b_page;
static uint64_t find_in(const unsigned char *p, uint64_t n, unsigned char t,
                        uint64_t from) {
  for (uint64_t i = from; i < n; i++)
    if (p[i] == t)
      return i;
  return n;
}
static uint64_t count_in(const unsigned char *p, uint64_t n, unsigned char t,
                         uint64_t from) {
  uint64_t c = 0;
  for (uint64_t i = from; i < n; i++)
    c += p[i] == t;
  return c;
}
static bool blank(unsigned char c) { return c == ' ' || (c >= 9 && c <= 13); }
static uint64_t words_in(const unsigned char *p, uint64_t n, unsigned char t,
                         uint64_t from) {
  uint64_t c = 0;
  for (uint64_t i = from; i < n; i++)
    c += !blank(p[i]) && blank(i == from ? t : p[i - 1]);
  return c;
}
static uint64_t pair_in(const unsigned char *p, uint64_t n, unsigned char a,
                        unsigned char b, uint64_t from) {
  for (uint64_t i = from; i < n && i + 1 < n; i++)
    if (p[i] == a && p[i + 1] == b)
      return i;
  return n;
}
static void pairs(const unsigned char *p, uint64_t n, unsigned char a,
                  unsigned char b, uint64_t from) {
  REQUIRE(pair(p, n, a | (uint64_t)b << 8, from) == pair_in(p, n, a, b, from));
  ran++;
}
static void scans(const unsigned char *p, uint64_t n, unsigned char t,
                  uint64_t from) {
  /* Only the lowest byte of the target is one. */
  REQUIRE(find(p, n, t, from) == find_in(p, n, t, from));
  REQUIRE(count(p, n, t, from) == count_in(p, n, t, from));
  REQUIRE(words(p, n, t, from) == words_in(p, n, t, from));
  ran += 3;
  pairs(p, n, t, t, from);
  pairs(p, n, t, 'x', from);
  pairs(p, n, 'x', t, from);
}
/* Two buffers of five pages, with a page behind and one before each that no
   sequence may touch, and the sequences on a page of their own. */
static void place(void) {
  unsigned char *at[READERS];
  mapped =
      mmap(NULL, PAGES * PAGE, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  REQUIRE(mapped != MAP_FAILED);
  a_page = mapped + 2 * PAGE;
  b_page = mapped + 8 * PAGE;
  REQUIRE(!mprotect(mapped, PAGE, PROT_READ | PROT_WRITE) &&
          !mprotect(a_page, ROOM, PROT_READ | PROT_WRITE) &&
          !mprotect(b_page, ROOM, PROT_READ | PROT_WRITE));
  size_t off = 64; /* what calls may look at the bytes before a function */
  for (unsigned k = 0; k < READERS; k++) {
    at[k] = mapped + off;
    REQUIRE(off + readers[k].size < PAGE);
    memcpy(at[k], readers[k].code, readers[k].size);
    at[k][readers[k].size] = 0xc3;
    off += readers[k].size + 16;
  }
  REQUIRE(!mprotect(mapped, PAGE, PROT_READ | PROT_EXEC));
  memcpy(&find, &at[FIND], sizeof find);
  memcpy(&count, &at[COUNT], sizeof count);
  memcpy(&equal, &at[EQUAL], sizeof equal);
  memcpy(&prefix, &at[PREFIX], sizeof prefix);
  memcpy(&words, &at[WORDS], sizeof words);
  memcpy(&pair, &at[PAIR], sizeof pair);
}
/* One length between the pages, from both ends of the buffers. */
static void between_pages(uint64_t n) {
  for (unsigned ends = 0; ends < 4; ends++) {
    unsigned char *a = ends & 1 ? a_page + ROOM - n : a_page + (ends ? 1 : 0);
    unsigned char *b = ends & 2 ? b_page + ROOM - n : b_page + (ends ? 3 : 0);
    for (uint64_t k = 0; k < n; k++)
      a[k] = b[k] = (unsigned char)('a' + k % 23);
    scans(a, n, 0xff, 0);
    scans(a, n, 'a', 0);
    scans(a, n, 'a', n);
    REQUIRE(find(a, n, 'a', UINT64_MAX) == n);
    REQUIRE(!count(a, n, 'a', UINT64_MAX));
    REQUIRE(!words(a, n, ' ', UINT64_MAX));
    REQUIRE(pair(a, n, 'a' | 'b' << 8, UINT64_MAX) == n);
    REQUIRE(equal(a, n, b, n) == 1 && equal(a, n, a, n) == 1);
    REQUIRE(prefix(a, n, b, n) == 1 && prefix(a, n, b, 0) == 1);
    if (n) {
      REQUIRE(!equal(a, n, b, n - 1) && !prefix(a, n - 1, b, n));
      REQUIRE(prefix(a, n, b, n - 1) == 1);
    }
    /* A byte that differs: the first, the last, the middle one, and those on
       both sides of where 8,192 of them end. */
    const uint64_t places[] = {0, n - 1, n / 2, 8191, 8192};
    for (unsigned k = 0; k < sizeof places / sizeof *places; k++) {
      const uint64_t at = places[k];
      if (at >= n)
        continue;
      a[at] = 0xfe;
      scans(a, n, 0xfe, 0);
      scans(a, n, 0xfe, at);
      scans(a, n, 0xfe, at + 1);
      REQUIRE(!equal(a, n, b, n) && !prefix(a, n, b, n));
      a[at] = b[at];
    }
    ran++;
  }
}
/* Bytes on both sides of what a blank is, with the sign bit as well, in every
   length at every place of 16. The byte before the first one is given, and the
   one in memory there must not count. */
static void words_and_pairs(void) {
  static const unsigned char some[] = {8,   9,   13,   14,   32,   33,  'a',
                                       'b', 'a', 0x89, 0xa0, 0xff, 0x0, ' '};
  now = "words and pairs";
  uint64_t x = 88172645463325252u;
  for (uint64_t off = 0; off < 16; off++)
    for (uint64_t n = 0; n <= 200; n++) {
      unsigned char *p = n & 1 ? a_page + ROOM - n : a_page + PAGE + off;
      for (uint64_t k = 0; k < n; k++) {
        x ^= x << 13, x ^= x >> 7, x ^= x << 17;
        p[k] = some[x % sizeof some];
      }
      for (unsigned k = 0; k < sizeof some; k++) {
        const uint64_t from = k < 4 ? 0 : x % (n + 2) * k / sizeof some;
        REQUIRE(words(p, n, some[k], from) == words_in(p, n, some[k], from));
        ran++;
        pairs(p, n, some[k], some[(k + n) % sizeof some], from);
      }
    }
  /* Every other byte begins a word: a counter of each byte gets one a round. */
  now = "every other byte";
  for (unsigned k = 0; k < ROOM; k++)
    a_page[k] = k & 1 ? 'a' : '\t';
  for (uint64_t n = 0; n <= ROOM; n += n < 4000 || n > 4200 ? 61 : 1) {
    REQUIRE(words(a_page, n, ' ', 0) == n / 2);
    REQUIRE(words(a_page + ROOM - n, n, 'x', 0) == n / 2);
  }
}
static void on_the_host(void) {
  static const uint64_t longer[] = {255,  256,   257,   1023,  1024, 1025, 4031,
                                    4032, 4033,  4095,  4096,  4097, 4111, 8160,
                                    8191, 8192,  8193,  8207,  8208, 8209, 8240,
                                    8255, 12288, 16320, 16384, 20472};
  now = "between pages";
  place();
  for (uint64_t n = 0; n <= 200; n++)
    between_pages(n);
  for (unsigned k = 0; k < sizeof longer / sizeof *longer; k++)
    between_pages(longer[k]);
  /* Each length at each place of 16, with nothing, with one match at each
     place, and with a match everywhere behind each place. */
  now = "every place";
  memset(a_page, 'x', ROOM);
  for (uint64_t off = 0; off < 16; off++)
    for (uint64_t n = 0; n <= 200; n++) {
      unsigned char *p = a_page + PAGE + off;
      /* What lies outside must not be found. */
      p[-1] = p[n] = 'y';
      scans(p, n, 'y', 0);
      for (uint64_t at = 0; at < n; at += n < 80 ? 1 : 7) {
        p[at] = 'y';
        scans(p, n, 'y', 0);
        scans(p, n, 'y', at / 2);
        scans(p, n, 'x', at);
        p[at] = 'x';
      }
      p[-1] = p[n] = 'x';
    }
  /* What is left when it is asked again behind each match, as a program does
     that takes a buffer line by line, with many and with few lines. */
  now = "again";
  for (unsigned step = 1; step <= 4099; step = step * 5 + 1) {
    for (unsigned k = 0; k < ROOM; k++)
      a_page[k] = k % step == step - 1 ? '\n' : 'x';
    uint64_t lines = 0;
    for (uint64_t at = 0; at < ROOM; at++, lines++) {
      const uint64_t next = find(a_page, ROOM, '\n', at);
      REQUIRE(next == find_in(a_page, ROOM, '\n', at));
      if (next == ROOM)
        break;
      at = next;
    }
    REQUIRE(lines == ROOM / step && count(a_page, ROOM, '\n', 0) == lines);
  }
  /* All of them match, so that the counter of a byte is full. */
  now = "every byte matches";
  memset(a_page, 0x5a, ROOM);
  for (uint64_t n = 0; n <= ROOM; n += n < 4000 || n > 4200 ? 61 : 1)
    REQUIRE(count(a_page + ROOM - n, n, 0x5a, 0) == n);
  REQUIRE(count(a_page, ROOM, 0x5a, 17) == ROOM - 17);
  words_and_pairs();
  REQUIRE(!munmap(mapped, PAGES * PAGE));
}
#endif
/* The functions of the library above them. */
static void above(void) {
  now = "std::text";
  Program *p = build(
      "import std::text fn main()->u64{"
      "let a=b\"hello world 0123456789abcdef\" "
      "let b=b\"hello world 0123456789abcdef\" let none=b\"\" let mut ok=0 "
      "if text::equals(a,b)&&text::equals(a,a){ok=ok+1} "
      "if "
      "text::starts_with(a,b\"hello\")&&!text::starts_with(b\"hi\",a){ok=ok+2} "
      "let f=text::find_byte(a,'f',0) if f.ok&&f.index==27{ok=ok+4} "
      "if text::count_byte(a,'l',0)==3{ok=ok+8} "
      "if text::find_bytes(a,b\"0123\",0).index==12{ok=ok+16} "
      "if text::contains(a,b\"abcdef\")&&!text::contains(a,b\"abcdeg\")"
      "{ok=ok+32} "
      "if text::split_once(a,' ').index==5{ok=ok+64} "
      "if !text::find_byte(none,'a',0).ok&&text::count_byte(none,'a',0)==0&&"
      "!text::contains(none,a)&&text::contains(none,none){ok=ok+128} "
      "if text::count_words(a,32u8,0)==3&&text::count_words(a,'x',0)==2&&"
      "text::count_words(a,32u8,5)==2&&text::count_words(none,32u8,0)==0"
      "{ok=ok+256} "
      "if text::find_bytes(a,b\"lo\",0).index==3&&"
      "text::find_bytes(a,b\"ef\",0).index==26&&"
      "!text::find_bytes(a,b\"fe\",0).ok&&"
      "text::find_pair(a,'o',32u8,0).index==4&&"
      "!text::find_pair(none,'o',32u8,0).ok&&"
      "text::find_bytes(a,b\"f\",3).index==27{ok=ok+512} ok}");
  uint64_t v = 0;
  Error e;
  REQUIRE(evaluate(p, &v, &e) && v == 1023);
  Object object;
  REQUIRE(emit_once(p, find_target("x86_64-linux"), &object, &e));
  free_object(&object);
  release(p);
}
int main(void) {
  sequences();
#if RUNS_NATIVE
  on_the_host();
#endif
  above();
  asks_nothing();
  printf("sequences accepted: %u, refused: %u, scans run: %lu\n", accepted,
         refused, ran);
  return 0;
}
