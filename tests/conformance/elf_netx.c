/* The file that the linker of Linux makes of a program with std::netx:

     elf_netx_test SOURCE IMAGE

   IMAGE is what the driver made of SOURCE. The object is made here again. Then
   the code of the program, its calls, the names that say where they go and what
   says how the file is mapped are changed, and none of it may pass. The runtime
   that is linked in is not compared by the witness: that it is the one of this
   build is what the driver sees to. */
#include "backend/native/native.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s\n", __LINE__, #x);                   \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
enum {
  PHDR = 56,
  SHDR = 64,
  SYM = 24,
  RELA = 24,
  MAPPED = 1,
  STACK = 0x6474e551
};
static unsigned long refused;
static uint64_t get(const unsigned char *at, unsigned bytes) {
  uint64_t v = 0;
  while (bytes--)
    v = v << 8 | at[bytes];
  return v;
}
static void set(unsigned char *at, uint64_t v, unsigned bytes) {
  for (unsigned k = 0; k < bytes; k++)
    at[k] = (unsigned char)(v >> 8 * k);
}
static unsigned char *load(const char *name, size_t *size) {
  FILE *f = fopen(name, "rb");
  REQUIRE(f && !fseek(f, 0, SEEK_END));
  const long n = ftell(f);
  REQUIRE(n > 0 && !fseek(f, 0, SEEK_SET));
  unsigned char *b = malloc((size_t)n);
  REQUIRE(b && fread(b, 1, (size_t)n, f) == (size_t)n && !fclose(f));
  *size = (size_t)n;
  return b;
}
static Object object;
static unsigned char *image;
static size_t size;
static bool passes(void) { return matches_object(&object, image, size); }
/* Every one of these bits says something. */
static void changed(size_t at, unsigned bytes, uint64_t bits) {
  for (unsigned k = 0; k < 8 * bytes; k++) {
    if (!(bits >> k & 1))
      continue;
    image[at + k / 8] ^= (unsigned char)(1u << k % 8);
    if (passes()) {
      fprintf(stderr, "accepted: byte %zu bit %u\n", at + k / 8, k % 8);
      exit(1);
    }
    image[at + k / 8] ^= (unsigned char)(1u << k % 8);
    refused++;
  }
}
/* The same for one value that would say something else. */
static void as(size_t at, unsigned bytes, uint64_t value) {
  const uint64_t was = get(image + at, bytes);
  REQUIRE(was != value);
  set(image + at, value, bytes);
  if (passes()) {
    fprintf(stderr, "accepted: byte %zu as %llx\n", at,
            (unsigned long long)value);
    exit(1);
  }
  set(image + at, was, bytes);
  refused++;
}
/* A segment that has more in the file than in memory. Nothing else may be wrong
   with it, or another rule could refuse it first: as much as there is memory
   for passes, and one byte more does not. The file gets bytes at its end, which
   nothing reads, so that there are as many as the segment says. */
static void overfull(size_t at) {
  const uint64_t stored = get(image + at + 32, 8),
                 taken = get(image + at + 40, 8);
  const size_t whole = size, needs = get(image + at + 8, 8) + taken + 1;
  if (needs > size) {
    unsigned char *more = realloc(image, needs);
    REQUIRE(more);
    memset(more + size, 0, needs - size);
    image = more;
    size = needs;
  }
  set(image + at + 32, taken, 8);
  REQUIRE(passes());
  as(at + 32, 8, taken + 1);
  set(image + at + 32, stored, 8);
  size = whole;
  REQUIRE(passes());
}
static size_t segment(uint32_t kind, uint32_t flags) {
  const size_t table = get(image + 32, 8);
  for (unsigned k = 0; k < get(image + 56, 2); k++)
    if (get(image + table + k * PHDR, 4) == kind &&
        get(image + table + k * PHDR + 4, 4) == flags)
      return table + k * PHDR;
  fprintf(stderr, "no segment %x %x\n", (unsigned)kind, (unsigned)flags);
  exit(1);
}
static size_t section(const unsigned char *file, uint32_t kind) {
  const size_t table = get(file + 40, 8);
  for (unsigned k = 0; k < get(file + 60, 2); k++)
    if (get(file + table + k * SHDR + 4, 4) == kind)
      return table + k * SHDR;
  fprintf(stderr, "no section of kind %u\n", (unsigned)kind);
  exit(1);
}
/* The symbols of a file and their names. */
typedef struct {
  size_t at, count, names;
} Symbols;
static Symbols symbols_of(const unsigned char *file) {
  const size_t s = section(file, 2);
  const size_t table = get(file + 40, 8);
  return (Symbols){get(file + s + 24, 8), get(file + s + 32, 8) / SYM,
                   get(file + table + get(file + s + 40, 4) * SHDR + 24, 8)};
}
static const char *name_of(const unsigned char *file, const Symbols *s,
                           size_t k) {
  return (const char *)file + s->names + get(file + s->at + k * SYM, 4);
}
static size_t find(const Symbols *s, const char *name) {
  for (size_t k = 0; k < s->count; k++)
    if (!strcmp(name_of(image, s, k), name))
      return s->at + k * SYM;
  fprintf(stderr, "no symbol %s\n", name);
  exit(1);
}
/* The object, as the witness is given it: with the text that was checked and
   its calls. Here both are read back from the object, so they agree at first.
 */
static void unlinked(const Program *p) {
  unsigned char *o = object.bytes;
  const Symbols names = symbols_of(o);
  const size_t rows = get(o + section(o, 4) + 24, 8),
               first = get(o + 40, 8) + get(o + section(o, 4) + 44, 4) * SHDR;
  const uint32_t nlinks = (uint32_t)(get(o + section(o, 4) + 32, 8) / RELA),
                 nf = p->ir.nf;
  Link *link = calloc(nlinks + 1, sizeof *link);
  uint32_t *start = calloc(nf, sizeof *start), *end = calloc(nf, sizeof *end),
           routine[ROUTINES], outside = 0, own = 0, spare = 0;
  REQUIRE(link && start && end);
  Text t = {.p = &p->ir,
            .text = o + get(o + first + 24, 8),
            .size = (uint32_t)get(o + first + 32, 8),
            .nf = nf,
            .start = start,
            .end = end,
            .links = link,
            .nlinks = nlinks,
            .main_id = p->ir.main_id,
            .mode = MODE_APPLICATION,
            .system = OS_LINUX};
  uint32_t *means = calloc(names.count, sizeof *means);
  REQUIRE(means && names.count > nf);
  for (uint32_t k = 1; k < names.count; k++) {
    const unsigned char *s = o + names.at + k * SYM;
    const uint32_t at = (uint32_t)get(s + 8, 8);
    const char *name = name_of(o, &names, k);
    if (k <= nf) {
      start[k - 1] = at;
      end[k - 1] = at + (uint32_t)get(s + 16, 8);
      means[k] = k - 1;
    } else if (!get(s + 6, 2)) {
      outside = outside ? outside : k;
      for (uint32_t c = 0; c < NETX_CALLS; c++) {
        static const char *const call[NETX_CALLS] = {
            "bind", "connect", "accept",     "recv",   "send",
            "wait", "ctl",     "tls_config", "resolve"};
        if (!strcmp(name + 9, call[c]))
          means[k] = LINK_EXTERNAL(EXTERNAL_NETX_BIND + c);
      }
      REQUIRE(means[k]);
    } else if (!strcmp(name, "_start"))
      t.entry = at;
    else
      for (uint32_t r = 0; r < ROUTINES; r++)
        if (!strcmp(name, routine_name[r])) {
          t.routine[r] = at;
          means[k] = LINK_ROUTINE(r);
        }
  }
  for (uint32_t k = 0; k < nlinks; k++) {
    link[k].at = (uint32_t)get(o + rows + k * RELA, 8);
    link[k].target = means[get(o + rows + k * RELA + 12, 4)];
    if (get(o + rows + k * RELA + 12, 4) >= outside)
      own = k;
    else if (link[k].at >= t.entry)
      spare = k;
  }
#define SEEN witness_object(&t, object.bytes, object.size)
  REQUIRE(outside && own && spare && SEEN && witness_runtime(&t, routine));
  /* What the linker has to find, and all that is said of it. */
  for (size_t at = names.at + outside * SYM; at < names.at + names.count * SYM;
       at++)
    for (unsigned bit = 0; bit < 8; bit++, refused++) {
      o[at] ^= (unsigned char)(1u << bit);
      REQUIRE(!SEEN);
      o[at] ^= (unsigned char)(1u << bit);
    }
  for (uint32_t k = outside; k < names.count; k++) {
    unsigned char *name = o + names.names + get(o + names.at + k * SYM, 4);
    for (size_t j = 0; j <= strlen((const char *)name); j++, refused++) {
      name[j] ^= 1;
      REQUIRE(!SEEN);
      name[j] ^= 1;
    }
    /* A call goes to the function that the operation means and no other. */
    const uint64_t was = get(o + rows + own * RELA + 12, 4);
    if (k == was)
      continue;
    set(o + rows + own * RELA + 12, k, 4);
    REQUIRE(!SEEN);
    set(o + rows + own * RELA + 12, was, 4);
    refused++;
  }
  /* The same name twice. */
  const uint64_t name = get(o + names.at + outside * SYM, 4);
  set(o + names.at + outside * SYM, get(o + names.at + (outside + 1) * SYM, 4),
      4);
  REQUIRE(!SEEN);
  set(o + names.at + outside * SYM, name, 4);
  /* The runtime of Erydan calls nothing outside, though all agree on it. */
  const uint32_t target = link[spare].target;
  const uint64_t symbol = get(o + rows + spare * RELA + 12, 4);
  link[spare].target = means[outside];
  set(o + rows + spare * RELA + 12, outside, 4);
  REQUIRE(!SEEN && !witness_runtime(&t, routine));
  set(o + rows + spare * RELA + 12, symbol, 4);
  link[spare].target = target;
  /* Nor is there one call more in it, of whatever. */
  t.nlinks++;
  for (uint32_t external = 0; external < EXTERNALS; external++, refused++) {
    link[nlinks] = (Link){.at = link[nlinks - 1].at + 8,
                          .target = LINK_EXTERNAL(external)};
    REQUIRE(link[nlinks].at + 4 < t.size && !witness_runtime(&t, routine));
  }
  t.nlinks--;
  REQUIRE(SEEN);
  free(means);
  free(link);
  free(start);
  free(end);
}
int main(int argc, char **argv) {
  REQUIRE(argc == 3);
  Error e = {0};
  size_t length;
  unsigned char *source = load(argv[1], &length);
  Program *p = compile(source, length, &e);
  REQUIRE(p && emit_native_mode(p, find_target("x86_64-linux"),
                                MODE_APPLICATION, &object, &e));
  image = load(argv[2], &size);
  REQUIRE(passes());
  unlinked(p);
  const unsigned char *o = object.bytes;
  const size_t runs = segment(MAPPED, 5), writes = segment(MAPPED, 6),
               stack = segment(STACK, 6), links = section(o, 4),
               first = get(o + 40, 8) + get(o + links + 44, 4) * SHDR;
  const uint64_t own = get(o + first + 32, 8), entry = get(image + 24, 8),
                 home = get(image + runs + 16, 8);
  const size_t begin = get(image + runs + 8, 8);
  /* The text of the object is the first that the linker puts there. */
  REQUIRE(own > 4096 && own < get(image + runs + 32, 8) && entry - home < own);
  for (size_t at = 0; at + 4 <= own;
       at += at < 512 || own - at < 1024 ? 4 : 244)
    changed(begin + at, 4, at % 3 ? 0x80000001 : UINT32_MAX);
  /* Each call of the runtime, and the name that it goes by. */
  const Symbols names = symbols_of(o), linked = symbols_of(image);
  const size_t another = find(&linked, "epoll_wait");
  unsigned calls = 0, called = 0;
  char seen[16][32];
  for (uint64_t k = 0; k < get(o + links + 32, 8) / RELA; k++) {
    const unsigned char *link = o + get(o + links + 24, 8) + k * RELA;
    const size_t at = begin + get(link, 8), symbol = get(link + 12, 4);
    changed(at, 4, UINT32_MAX);
    if (get(o + names.at + symbol * SYM + 6, 2))
      continue;
    calls++;
    const char *name = name_of(o, &names, symbol);
    REQUIRE(!strncmp(name, "ery_netx_", 9) && strlen(name) < sizeof *seen);
    const size_t there = find(&linked, name);
    /* Into the code of the program, and to another function of the runtime. */
    as(at, 4, (uint32_t)(begin - at - 4));
    as(at, 4, (uint32_t)(get(image + another + 8, 8) - home + begin - at - 4));
    unsigned known = 0;
    while (known < called && strcmp(seen[known], name))
      known++;
    if (known < called)
      continue;
    REQUIRE(called < sizeof seen / sizeof *seen);
    strcpy(seen[called++], name);
    changed(there, 4, UINT32_MAX);
    changed(there + 4, 1, UINT8_MAX);
    as(there + 6, 2, 0);
    changed(there + 8, 8, UINT64_MAX);
    /* Two of one name, of which the call could mean either. */
    as(another, 4, get(image + there, 4));
  }
  /* All of them, for the module is compiled whole. */
  REQUIRE(called == 9 && calls > called);
  /* A name that is said to lie in the code of the program, with every call of
     it going there. */
  {
    const size_t there = find(&linked, "ery_netx_ctl");
    const uint64_t was = get(image + there + 8, 8), to = home;
    for (unsigned lie = 1; lie < 2; lie--) {
      set(image + there + 8, lie ? to : was, 8);
      for (uint64_t k = 0; k < get(o + links + 32, 8) / RELA; k++) {
        const unsigned char *link = o + get(o + links + 24, 8) + k * RELA;
        if (strcmp(name_of(o, &names, get(link + 12, 4)), "ery_netx_ctl"))
          continue;
        const uint64_t at = get(link, 8);
        set(image + begin + at, (lie ? to : was) - home - at - 4, 4);
      }
      REQUIRE(passes() == !lie);
    }
    refused++;
  }
  /* How the kernel maps the file, and where it begins. */
  changed(24, 8, UINT64_MAX);
  changed(runs + 4, 4, UINT32_MAX);
  changed(runs + 8, 8, UINT64_MAX);
  changed(runs + 16, 8, UINT64_MAX);
  changed(runs + 32, 8, UINT64_MAX);
  changed(runs + 40, 8, UINT64_MAX);
  as(writes + 4, 4, 7);                  /* written and run */
  as(writes + 4, 4, 5);                  /* a second segment that runs */
  as(writes + 16, 8, home);              /* over the code */
  as(writes + 40, 8, UINT64_C(1) << 40); /* more than there is room for */
  as(writes + 40, 8, 1);
  overfull(writes);
  changed(stack, 4, UINT32_MAX);
  as(stack + 4, 4, 7);
  /* Kinds of segment that somebody else would follow: dynamic linking, an
     interpreter and the storage of threads. */
  static const uint32_t other[] = {2, 3, 7, 0};
  for (unsigned k = 0; k < sizeof other / sizeof *other; k++) {
    as(runs, 4, other[k]);
    if (other[k])
      as(writes, 4, other[k]);
  }
  /* What the program has in memory and the kernel would not map: a segment that
     became a note, and a section that is elsewhere or too long. A segment may
     hold the headers of the file alone, which nothing needs. */
  const size_t rows = get(image + 40, 8);
  unsigned lost = 0;
  for (size_t at = rows; at < rows + get(image + 60, 2) * SHDR; at += SHDR) {
    if (!(get(image + at + 8, 8) & 2))
      continue;
    const uint64_t address = get(image + at + 16, 8);
    size_t held = get(image + 32, 8);
    while (get(image + held, 4) != MAPPED ||
           address < get(image + held + 16, 8) ||
           address - get(image + held + 16, 8) >= get(image + held + 40, 8))
      held += PHDR;
    REQUIRE(held < 64 + get(image + 56, 2) * PHDR);
    as(held, 4, 4);
    as(at + 16, 8, address + (UINT64_C(1) << 40));
    as(at + 16, 8, 0);
    as(at + 32, 8, UINT64_C(1) << 40);
    if (get(image + at + 4, 4) != 8)
      as(at + 24, 8, get(image + at + 24, 8) + 1);
    as(at + 8, 8, 7); /* written and run */
    lost++;
  }
  REQUIRE(lost > 3); /* code, what is only read, data and what begins empty */
  /* Sections by which the file would not be complete: links that are left to
     do, dynamic linking, functions before the entry, storage of threads. */
  const size_t table = get(image + 40, 8);
  static const uint32_t left[] = {4, 5, 6, 9, 11, 14, 15, 16, 17, 0x6ffffff6};
  for (unsigned k = 0; k < sizeof left / sizeof *left; k++)
    as(table + SHDR + 4, 4, left[k]);
  as(table + SHDR + 8, 8, 0x406);
  const size_t said = section(image, 2);
  as(said + 4, 4, 1); /* no names at all */
  changed(said + 24, 8, UINT64_MAX);
  changed(said + 40, 4, UINT32_MAX);
  changed(said + 56, 8, UINT64_MAX);
  changed(40, 8, UINT64_MAX);
  as(60, 2, 0);
  as(60, 2, 65535);
  for (size_t n = size; n; n = n * 15 / 16) {
    const size_t whole = size;
    size = n - 1;
    REQUIRE(!passes());
    size = whole;
  }
  REQUIRE(passes());
  printf("files refused: %lu, calls of the runtime: %u of %u functions\n",
         refused, calls, called);
  free(image);
  free(source);
  free_object(&object);
  release(p);
  return 0;
}
