/* Differential check for the ELF64 writers in Erydan (elf_image.ery and
   elf_object.ery) against the C reference implementations (image.c and elf.c).
   Verifies byte-for-byte identity across applications, runtime kinds, library
   exports, boundary text sizes, large (> HEAP_CELLS) link patching, and
   rejection of insufficient buffers or invalid patch offsets. */
#include "backend/native/native.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define write_image image_erydan
bool write_image(const Text *, unsigned char **, size_t *);
#include "backend/native/image_part.c"
#undef write_image
bool elf_erydan(const Text *, unsigned char **, size_t *);
uint64_t test_elf_object_header(uint64_t, uint64_t, uint64_t, unsigned char *,
                                uint64_t);
uint64_t test_elf_object_relas(const uint64_t *, uint64_t, unsigned char *,
                               uint64_t);
uint64_t test_elf_object_syms(const uint64_t *, uint64_t, unsigned char *,
                              uint64_t);
uint64_t test_elf_object_sections(const uint64_t *, uint64_t, unsigned char *,
                                  uint64_t);

#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s\n", __LINE__, #x);                   \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)

static unsigned long checked_images, checked_objects, checked_errors;

static void check_image_pair(const Text *t) {
  unsigned char *a = NULL, *b = NULL;
  size_t sa = 0, sb = 0;
  REQUIRE(write_image(t, &a, &sa));
  REQUIRE(image_erydan(t, &b, &sb));
  REQUIRE(sa == sb && !memcmp(a, b, sa));
  free(a);
  free(b);
  checked_images++;
}

static void check_elf_pair(const Text *t) {
  unsigned char *a = NULL, *b = NULL;
  size_t sa = 0, sb = 0;
  REQUIRE(write_elf(t, &a, &sa));
  REQUIRE(elf_erydan(t, &b, &sb));
  REQUIRE(sa == sb && !memcmp(a, b, sa));
  free(a);
  free(b);
  checked_objects++;
}

static void check_program(const char *source, Mode mode, bool library) {
  Error e;
  Program *p = compile((const unsigned char *)source, strlen(source), &e);
  REQUIRE(p);
  Object c_obj, c_img;
  if (library) {
    const Source root = {
        .name = "lib.ery",
        .text = (const unsigned char *)source,
        .bytes = strlen(source),
    };
    REQUIRE(emit_library(p, find_target("x86_64-linux"), &root, &c_obj, &e));
  } else {
    REQUIRE(emit_program(p, find_target("x86_64-linux"), mode, &c_obj, &c_img,
                         &e));
    free_object(&c_img);
  }
  free_object(&c_obj);
  release(p);
}

static void check_synthetic_exported_elf(void) {
  const char src[] = "export fn alpha(a:u64)->u64{a} export fn beta(a:u64)->u64{a}";
  Function fn_tbl[2] = {
      {.name = {.start = 10, .end = 15}},
      {.name = {.start = 41, .end = 45}},
  };
  IR ir = {.f = fn_tbl, .nf = 2};
  uint32_t exported[2] = {0, 1};
  unsigned char code[128] = {0};
  uint32_t starts[4] = {0, 32, 64, 96};
  uint32_t ends[4] = {32, 64, 96, 120};
  Link link = {.at = 8, .target = 0};
  Text t = {.p = &ir,
            .source = (const unsigned char *)src,
            .text = code,
            .size = sizeof code,
            .entry = 0,
            .nf = 2,
            .start = starts,
            .end = ends,
            .links = &link,
            .nlinks = 1,
            .exported = exported,
            .nexported = 2};
  t.routine[ROUTINE_TRAP] = 120;
  check_elf_pair(&t);
}

static void check_synthetic_image(uint32_t size, uint32_t entry,
                                  uint32_t nlinks, uint32_t nf) {
  unsigned char *code = calloc(1, size ? size : 1);
  REQUIRE(code);
  for (uint32_t k = 0; k < size; k++)
    code[k] = (unsigned char)(k * 37u + 13u);
  uint32_t *starts = calloc(nf ? nf : 1, sizeof *starts);
  uint32_t *ends = calloc(nf ? nf : 1, sizeof *ends);
  Link *links = calloc(nlinks ? nlinks : 1, sizeof *links);
  REQUIRE(starts && ends && links);
  for (uint32_t k = 0; k < nf; k++) {
    starts[k] = size ? (k * 17u) % size : 0;
    ends[k] = size;
  }
  for (uint32_t k = 0; k < nlinks; k++) {
    const uint32_t at = (k * 13u) % (size - 4);
    links[k].at = at;
    links[k].target = (k % 2 == 0 || !nf) ? (UINT32_MAX - (k % ROUTINES))
                                          : (k % nf);
  }
  Text t = {.text = code,
            .size = size,
            .entry = entry,
            .nf = nf,
            .start = starts,
            .end = ends,
            .links = links,
            .nlinks = nlinks};
  for (uint32_t k = 0; k < ROUTINES; k++)
    t.routine[k] = size ? (k * 29u + 5u) % size : 0;
  check_image_pair(&t);
  free(code);
  free(starts);
  free(ends);
  free(links);
}

static void check_synthetic_elf(uint32_t size, uint32_t nf, uint32_t nlinks,
                                unsigned nroutines) {
  unsigned char *code = calloc(1, size ? size : 1);
  REQUIRE(code);
  for (uint32_t k = 0; k < size; k++)
    code[k] = (unsigned char)(k * 19u + 7u);
  uint32_t *starts = calloc(nf, sizeof *starts);
  uint32_t *ends = calloc(nf, sizeof *ends);
  Link *links = calloc(nlinks ? nlinks : 1, sizeof *links);
  REQUIRE(starts && ends && links);
  for (uint32_t k = 0; k < nf; k++) {
    starts[k] = (size * k) / (nf + 1);
    ends[k] = (size * (k + 1)) / (nf + 1);
  }
  uint32_t trap_at = size ? size - 1 : 0;
  Text t = {.text = code,
            .size = size,
            .entry = starts[0],
            .nf = nf,
            .start = starts,
            .end = ends,
            .links = links,
            .nlinks = nlinks};
  for (uint32_t k = 0; k < nroutines && k < ROUTINES; k++)
    t.routine[k] = (size * (k + 1)) / (nroutines + 2);
  t.routine[ROUTINE_TRAP] = trap_at;
  for (uint32_t k = 0; k < nlinks; k++) {
    links[k].at = size > 4 ? (k * 11u) % (size - 4) : 0;
    links[k].target = (k % 3 == 0 && nroutines)
                          ? (UINT32_MAX - (k % nroutines))
                          : (k % nf);
  }
  check_elf_pair(&t);
  free(code);
  free(starts);
  free(ends);
  free(links);
}

/* Calls of the runtime of std::netx: each of the nine alone, all of them more
   than once and out of order, and beside a library's exports. */
static void check_external_elf(void) {
  enum { CALLS = EXTERNAL_NETX_RESOLVE - EXTERNAL_NETX_BIND + 1, LINKS = 600 };
  static unsigned char code[LINKS * 8];
  static Link links[LINKS];
  uint32_t starts[2] = {0, 32}, ends[2] = {sizeof code - 16, 64};
  Text t = {.text = code,
            .size = sizeof code,
            .nf = 1,
            .start = starts,
            .end = ends,
            .links = links};
  t.routine[ROUTINE_TRAP] = sizeof code - 16;
  for (uint32_t k = 0; k < CALLS; k++) {
    links[0] = (Link){.at = 4, .target = LINK_EXTERNAL(EXTERNAL_NETX_BIND + k)};
    t.nlinks = 1;
    check_elf_pair(&t);
  }
  for (uint32_t k = 0; k < LINKS; k++)
    links[k] = (Link){
        .at = 8 * k,
        .target = k % 5   ? LINK_EXTERNAL(EXTERNAL_NETX_RESOLVE - k * 7 % CALLS)
                  : k % 2 ? 0
                          : UINT32_MAX - ROUTINE_TRAP};
  t.nlinks = LINKS;
  check_elf_pair(&t);
  const char src[] = "export fn alpha(a:u64)->u64{a}";
  Function f = {.name = {.start = 10, .end = 15}};
  IR ir = {.f = &f, .nf = 1};
  uint32_t exported[1] = {0};
  t.p = &ir;
  t.source = (const unsigned char *)src;
  t.exported = exported;
  t.nexported = 1;
  check_elf_pair(&t);
}

static void check_refusals(void) {
  unsigned char small_hdr[175] = {0};
  uint64_t out = 0;
  ASK(out, elf_image_header, 0, 4096, small_hdr, sizeof small_hdr);
  REQUIRE(out > sizeof small_hdr);
  checked_errors++;

  unsigned char small_ehdr[63] = {0};
  out = test_elf_object_header(64, 7, 5, small_ehdr, sizeof small_ehdr);
  REQUIRE(out > sizeof small_ehdr);
  checked_errors++;

  unsigned char patch_buf[8] = {0};
  uint64_t bad_before[2] = {2, 10};
  ASK(out, elf_image_patch, patch_buf, sizeof patch_buf, 4, bad_before, 2);
  REQUIRE(out > 2);
  checked_errors++;

  uint64_t bad_tail[2] = {5, 10};
  ASK(out, elf_image_patch, patch_buf, sizeof patch_buf, 0, bad_tail, 2);
  REQUIRE(out > 2);
  checked_errors++;

  unsigned char small_rela[23] = {0};
  uint64_t rela_row[3] = {0, 1, 4};
  out = test_elf_object_relas(rela_row, 3, small_rela, sizeof small_rela);
  REQUIRE(out > sizeof small_rela);
  checked_errors++;

  unsigned char small_sym[23] = {0};
  uint64_t sym_row[5] = {1, 2, 1, 0, 4};
  out = test_elf_object_syms(sym_row, 5, small_sym, sizeof small_sym);
  REQUIRE(out > sizeof small_sym);
  checked_errors++;

  unsigned char small_shdr[63] = {0};
  uint64_t shdr_row[9] = {0};
  out = test_elf_object_sections(shdr_row, 9, small_shdr, sizeof small_shdr);
  REQUIRE(out > sizeof small_shdr);
  checked_errors++;

  /* Exercise the > HEAP_CELLS chunked fallback path in image_part.c. */
  const uint32_t big = HEAP_CELLS + 32;
  unsigned char *code = calloc(1, big);
  REQUIRE(code);
  uint32_t starts[2] = {16, big - 64}, ends[2] = {big - 64, big};
  Link links[3] = {
      {.at = 4, .target = 1},
      {.at = HEAP_CELLS + 4, .target = 0},
      {.at = big - 4, .target = UINT32_MAX - ROUTINE_TRAP},
  };
  Text t = {.text = code,
            .size = big,
            .entry = 16,
            .nf = 2,
            .start = starts,
            .end = ends,
            .links = links,
            .nlinks = 3};
  t.routine[ROUTINE_TRAP] = big - 16;
  check_image_pair(&t);

  /* Invalid link at end of > HEAP_CELLS buffer must fail cleanly. */
  links[2].at = big - 3;
  unsigned char *out_img = NULL;
  size_t out_size = 0;
  REQUIRE(!image_erydan(&t, &out_img, &out_size));
  checked_errors++;
  free(code);
}

int main(void) {
  /* Page boundaries and > AT_ONCE link/symbol batches. */
  check_synthetic_image(0, 0, 0, 1);
  check_synthetic_image(1, 0, 0, 1);
  check_synthetic_image(4095, 16, 12, 3);
  check_synthetic_image(4096, 32, 512, 5);
  check_synthetic_image(4097, 64, 513, 8);
  check_synthetic_image(8192, 0, 1200, 12);

  /* Multi-batch ELF relocations and symbols (AT_ONCE = 256). */
  check_synthetic_elf(0, 1, 0, 1);
  check_synthetic_elf(256, 2, 1, 3);
  check_synthetic_elf(4096, 256, 256, 6);
  check_synthetic_elf(8192, 300, 600, ROUTINES);

  check_synthetic_exported_elf();
  check_external_elf();
  check_program("fn main()->u64{7}", MODE_RESULT, false);
  check_program("import std::io fn main(){io::write(b\"a\").count}",
                MODE_APPLICATION, false);
  check_program("pub fn add(a:u64,b:u64)->u64{a+b} fn main()->u64{0}",
                MODE_RESULT, true);

  check_refusals();
  printf("elf_parts: %lu images, %lu objects, %lu refusals\n", checked_images,
         checked_objects, checked_errors);
  return 0;
}
