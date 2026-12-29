/* Separate translation unit for elf_part.c so its generated C helpers do not
   collide with elf_image_part.c when built with ERYDAN_C_PARTS=ON. */
#include "backend/native/native.h"
#define ELF_OBJECT_TEST_ALIAS
#define write_elf elf_erydan
bool write_elf(const Text *, unsigned char **, size_t *);
#include "backend/native/elf_part.c"
#undef write_elf

uint64_t test_elf_object_header(uint64_t table_at, uint64_t sections,
                                uint64_t names_index, unsigned char *out,
                                uint64_t room) {
  uint64_t res = 0;
  ASK(res, elf_object_header, table_at, sections, names_index, out, room);
  return res;
}

uint64_t test_elf_object_relas(const uint64_t *rows, uint64_t n,
                               unsigned char *out, uint64_t room) {
  uint64_t res = 0;
  ASK(res, elf_object_relas, rows, n, out, room);
  return res;
}

uint64_t test_elf_object_syms(const uint64_t *rows, uint64_t n,
                              unsigned char *out, uint64_t room) {
  uint64_t res = 0;
  ASK(res, elf_object_syms, rows, n, out, room);
  return res;
}

uint64_t test_elf_object_sections(const uint64_t *rows, uint64_t n,
                                  unsigned char *out, uint64_t room) {
  uint64_t res = 0;
  ASK(res, elf_object_sections, rows, n, out, room);
  return res;
}
