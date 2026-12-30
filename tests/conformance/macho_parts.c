/* The Mach-O object writer in Erydan (tooling/erydan/macho_object.ery, behind
   native/macho_part.c) against the C reference (native/macho.c, in `ery`).

     macho_parts_test
         texts of both machines, with and without exports, give the same bytes,
         and each function of the part refuses what no file can hold and a
         buffer that is too small
     macho_parts_test CLI DIR SOURCE...
         the library of each source that the driver writes, with the part, is
         the one that the compiler in C writes */
#include "backend/native/native.h"
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>

#define write_macho macho_erydan
bool write_macho(const Text *, unsigned char **, size_t *);
#include "backend/native/macho_part.c"
#undef write_macho
bool write_macho(const Text *, unsigned char **, size_t *);

#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s\n", __LINE__, #x);                   \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)

static unsigned long compared, refused;

static void same_pair(const Text *t) {
  unsigned char *a = NULL, *b = NULL;
  size_t n = 0, m = 0;
  REQUIRE(write_macho(t, &a, &n));
  REQUIRE(macho_erydan(t, &b, &m));
  REQUIRE(n == m && !memcmp(a, b, n));
  free(a);
  free(b);
  compared++;
}

/* A text of `size` bytes with `nf` functions, `nlinks` calls of which every
   third is one of the system, and `exports` exported functions. */
static void synthetic(Isa isa, uint32_t size, uint32_t nf, uint32_t nlinks,
                      unsigned routines, uint32_t exports) {
  unsigned char *code = calloc(1, size);
  uint32_t *start = calloc(nf + exports, sizeof *start);
  uint32_t *end = calloc(nf + exports, sizeof *end);
  Link *links = calloc(nlinks ? nlinks : 1, sizeof *links);
  static Function functions[8];
  static uint32_t exported[8];
  static const char source[] = "a bb ccc dddd eeeee ffffff ggggggg hhhhhhhh";
  static const Span name[8] = {{0, 1},   {2, 4},   {5, 8},   {9, 13},
                               {14, 19}, {20, 26}, {27, 34}, {35, 43}};
  static IR ir;
  REQUIRE(code && start && end && links && exports <= 8);
  for (uint32_t k = 0; k < size; k++)
    code[k] = (unsigned char)(k * 19u + 7u);
  for (uint32_t k = 0; k < nf + exports; k++) {
    start[k] = size / (nf + exports + 1) * k / 4 * 4;
    end[k] = size / (nf + exports + 1) * (k + 1) / 4 * 4;
  }
  for (uint32_t k = 0; k < exports; k++) {
    functions[k].name = name[k];
    exported[k] = k;
  }
  ir.f = functions;
  Text t = {.text = code,
            .size = size,
            .links = links,
            .nlinks = nlinks,
            .start = start,
            .end = end,
            .nf = nf,
            .system = OS_MACOS,
            .isa = isa,
            .entry = start[0],
            .p = &ir,
            .exported = exported,
            .nexported = exports,
            .source = (const unsigned char *)source,
            .source_bytes = sizeof source - 1};
  for (uint32_t k = 0; k < routines && k < ROUTINES; k++)
    t.routine[k] = size / (routines + 2) * (k + 1) / 4 * 4;
  for (uint32_t k = 0; k < nlinks; k++) {
    links[k].at = k * 4;
    REQUIRE(links[k].at + 4 <= size);
    links[k].target = k % 3 == 0               ? LINK_EXTERNAL(k % EXTERNALS)
                      : k % 3 == 1 && routines ? UINT32_MAX - k % routines
                                               : k % nf;
  }
  same_pair(&t);
  free(code);
  free(start);
  free(end);
  free(links);
}

static void refusals(void) {
  unsigned char out[512] = {0};
  uint64_t at[5] = {0}, made = 0;
  /* Layout: the sizes at which a file cannot hold what it is asked to. */
  const uint64_t layouts[][4] = {
      {1u << 28, 0, 1, 1},   {0, (1u << 24) + 1, 1, 1}, {0, 0, 1u << 24, 1},
      {0, 0, 1, 1u << 31},   {UINT64_MAX, 0, 1, 1},     {0, UINT64_MAX, 1, 1},
      {0, 0, UINT64_MAX, 1}, {0, 0, 1, UINT64_MAX}};
  for (unsigned k = 0; k < sizeof layouts / sizeof *layouts; k++) {
    ASK(made, macho_layout, layouts[k][0], layouts[k][1], layouts[k][2],
        layouts[k][3], at, 5);
    REQUIRE(made == 0);
    refused++;
  }
  ASK(made, macho_layout, (1u << 28) - 1, 1u << 24, (1u << 24) - 1,
      (1u << 31) - 1, at, 5);
  REQUIRE(made == 5 && at[4] == at[3] + (1u << 31) - 1);
  ASK(made, macho_layout, 0, 0, 1, 1, at, 4);
  REQUIRE(made == 0);
  const uint64_t counts[5] = {0, 0, 1, 0, 7};
  ASK(made, macho_header, 0, 0, counts, 5, at, 5, out, 311);
  REQUIRE(made == 312);
  ASK(made, macho_header, 0, 0, counts, 4, at, 5, out, 312);
  REQUIRE(made == 314);
  /* The machine is 0 or 1. */
  ASK(made, macho_header, 2, 0, counts, 5, at, 5, out, 312);
  REQUIRE(made == 314);
  refused += 4;
  /* Relocations: beyond the text, an unknown symbol, a row without its pair and
     a buffer that is one byte short. */
  const uint64_t row[2] = {12, 1}, past[2] = {13, 1}, unknown[2] = {12, 2};
  ASK(made, macho_relocations, row, 2, 16, 2, out, 8);
  REQUIRE(made == 8);
  ASK(made, macho_relocations, past, 2, 16, 2, out, 8);
  REQUIRE(made == 10);
  ASK(made, macho_relocations, unknown, 2, 16, 2, out, 8);
  REQUIRE(made == 10);
  ASK(made, macho_relocations, row, 1, 16, 2, out, 8);
  REQUIRE(made == 10);
  ASK(made, macho_relocations, row, 2, 3, 2, out, 8);
  REQUIRE(made == 10);
  ASK(made, macho_relocations, row, 2, 16, 2, out, 7);
  REQUIRE(made == 8);
  refused += 5;
  const uint64_t symbol_row[4] = {1, 14, 1, 0}, far_name[4] = {8, 14, 1, 0},
                 far_value[4] = {1, 14, 1, UINT64_C(1) << 32};
  ASK(made, macho_symbols, symbol_row, 4, 8, out, 16);
  REQUIRE(made == 16);
  ASK(made, macho_symbols, far_name, 4, 8, out, 16);
  REQUIRE(made == 18);
  ASK(made, macho_symbols, far_value, 4, 8, out, 16);
  REQUIRE(made == 18);
  ASK(made, macho_symbols, symbol_row, 3, 8, out, 16);
  REQUIRE(made == 18);
  ASK(made, macho_symbols, symbol_row, 4, 8, out, 15);
  REQUIRE(made == 16);
  refused += 4;
  /* Calls: a place or a target beyond the text, and on ARM64 a distance that no
     instruction has. */
  unsigned char word[4] = {0};
  ASK(made, macho_call, 0, 12, 0, 16, word, 4);
  REQUIRE(made == 4 && word[0] == 0xf0 && word[3] == 0xff);
  ASK(made, macho_call, 1, 8, 0, 16, word, 4);
  REQUIRE(made == 4 && word[0] == 0xfe && word[3] == 0x97);
  ASK(made, macho_call, 0, 13, 0, 16, word, 4);
  REQUIRE(made == 6);
  ASK(made, macho_call, 0, 0, 16, 16, word, 4);
  REQUIRE(made == 6);
  ASK(made, macho_call, 1, 0, 6, 16, word, 4);
  REQUIRE(made == 6);
  ASK(made, macho_call, 0, 0, 4, 16, word, 3);
  REQUIRE(made == 4);
  ASK(made, macho_call, 2, 0, 4, 16, word, 4);
  REQUIRE(made == 6);
  refused += 5;
}

extern char **environ;

static bool run(char *const *args) {
  pid_t child;
  int status = 0;
  return !posix_spawn(&child, args[0], NULL, NULL, args, environ) &&
         waitpid(child, &status, 0) == child && WIFEXITED(status) &&
         !WEXITSTATUS(status);
}

static unsigned char *read_all(const char *path, size_t *n) {
  static unsigned char bytes[1 << 21];
  FILE *f = fopen(path, "rb");
  REQUIRE(f);
  *n = fread(bytes, 1, sizeof bytes, f);
  REQUIRE(*n < sizeof bytes && !fclose(f));
  unsigned char *copy = malloc(*n ? *n : 1);
  REQUIRE(copy);
  memcpy(copy, bytes, *n);
  return copy;
}

static void library_pair(char *cli, const char *dir, char *path,
                         unsigned number) {
  size_t n, m;
  unsigned char *source = read_all(path, &n);
  Error e;
  Program *p = compile(source, n, &e);
  REQUIRE(p);
  const Source root = {.name = "lib", .text = source, .bytes = n};
  static const char *const targets[] = {"x86_64-macos", "aarch64-macos"};
  for (unsigned k = 0; k < 2; k++) {
    Object o;
    REQUIRE(emit_library(p, find_target(targets[k]), &root, &o, &e));
    char object[4096], header[4096];
    snprintf(object, sizeof object, "%s/%u-%u.o", dir, number, k);
    snprintf(header, sizeof header, "%s/%u-%u.h", dir, number, k);
    remove(object);
    remove(header);
    char *args[] = {cli,
                    "build",
                    path,
                    "--backend",
                    "native",
                    "--target",
                    (char *)targets[k],
                    "--object",
                    "--out",
                    object,
                    "--header",
                    header,
                    NULL};
    REQUIRE(run(args));
    unsigned char *made = read_all(object, &m);
    REQUIRE(m == o.size && !memcmp(made, o.bytes, m));
    free(made);
    free_object(&o);
    compared++;
  }
  release(p);
  free(source);
}

int main(int argc, char **argv) {
  if (argc > 3) {
    for (int k = 3; k < argc; k++)
      library_pair(argv[1], argv[2], argv[k], (unsigned)(k - 3));
    printf("%lu objects of the driver match\n", compared);
    return 0;
  }
  for (unsigned isa = 0; isa < 2; isa++) {
    const Isa machine = isa ? ISA_AARCH64 : ISA_X86_64;
    synthetic(machine, 64, 1, 0, 0, 0);
    synthetic(machine, 256, 2, 12, 3, 0);
    synthetic(machine, 512, 3, 30, ROUTINES, 2);
    synthetic(machine, 512, 3, 30, ROUTINES, 8);
    /* More symbols and relocations than one batch of the writer. */
    synthetic(machine, 8192, 700, 2000, ROUTINES, 0);
    /* A text larger than an entry of a part takes. */
    synthetic(machine, (1u << 20) + 4096, 5, 900, 4, 1);
  }
  refusals();
  printf("%lu texts match, %lu requests refused\n", compared, refused);
  return 0;
}
