/* ELF64 relocatable object writer backed by tooling/erydan/elf_object.ery.
   `stage` links elf.c (the C reference); `ery_self` links this file and the
   compiled elf_object part with no C fallback. witness_object verifies the
   emitted file against the accepted text and links. */
#include "backend/native/native.h"
#include <stdlib.h>
#include <string.h>
#ifdef ERYDAN_NATIVE_PARTS
#include "elf_object_part.h"
#include "part.h"
#define ASK(result, name, ...) ran(ery_##name(__VA_ARGS__, &(result)))
#else
#include "elf_object_part.c"
#define ASK(result, name, ...) (result) = erydan_##name(__VA_ARGS__)
#endif
enum {
  EHDR = 64,
  SHDR = 64,
  RELA = 24,
  SYM = 24,
  SECTIONS = 7,
  ELF_BATCH = 256,
  R_X86_64_PLT32 = 4
};
enum { TEXT = 1, RELOCATIONS, SYMBOLS, STRINGS, NAMES, NOTE };
enum { UNDEFINED = 0x10 }; /* a global symbol of no type */
static const char names[] =
    "\0.text\0.rela.text\0.symtab\0.strtab\0.shstrtab\0.note.GNU-stack";
enum {
  NAME_TEXT = 1,
  NAME_RELA = 7,
  NAME_SYMTAB = 18,
  NAME_STRTAB = 26,
  NAME_SHSTRTAB = 34,
  NAME_NOTE = 44
};
#ifndef ELF_OBJECT_TEST_ALIAS
const char *const routine_name[] = {
    "ery_trap",        "ery_enter",    "ery_leave",    "ery_alloc",
    "ery_new",         "ery_drop",     "ery_read",     "ery_write",
    "ery_error",       "ery_count",    "ery_argument", "ery_read_file",
    "ery_create_file", "ery_clock",    "ery_listen",   "ery_connect",
    "ery_wait",        "ery_readable", "ery_writable", "ery_accept",
    "ery_receive",     "ery_send",     "ery_close",    "ery_return",
    "ery_store_read",  "ery_store_commit", "ery_entropy",
    "ery_wall_clock",  "ery_setting"};
_Static_assert(sizeof routine_name / sizeof *routine_name == ROUTINES,
               "a name for each routine");
/* What an object can ask of the runtime of std::netx, by its external. */
static const char *const netx_name[NETX_CALLS] = {
    "ery_netx_bind", "ery_netx_connect",    "ery_netx_accept",
    "ery_netx_recv", "ery_netx_send",       "ery_netx_wait",
    "ery_netx_ctl",  "ery_netx_tls_config", "ery_netx_resolve"};
_Static_assert(EXTERNAL_NETX_RESOLVE - EXTERNAL_NETX_BIND == NETX_CALLS - 1,
               "a name for each call");
/* Which of them the links of a text name, and the place of each among those. */
uint32_t netx_called(const Text *t, uint32_t rank[NETX_CALLS],
                     const char *name[NETX_CALLS]) {
  bool called[NETX_CALLS] = {false};
  uint32_t n = 0;
  for (uint32_t k = 0; k < t->nlinks; k++) {
    const uint32_t external = LINK_EXTERNAL(0) - t->links[k].target;
    if (is_external_netx(external))
      called[external - EXTERNAL_NETX_BIND] = true;
  }
  for (uint32_t k = 0; k < NETX_CALLS; k++)
    if (called[k]) {
      rank[k] = n;
      name[n++] = netx_name[k];
    }
  return n;
}
unsigned digits(uint32_t v) {
  unsigned n = 1;
  while (v /= 10)
    n++;
  return n;
}
unsigned write_number(char *to, uint32_t v) {
  const unsigned n = digits(v);
  for (unsigned d = n; d-- > 0; v /= 10)
    to[d] = (char)('0' + v % 10);
  return n;
}
#endif
static uint64_t aligned(uint64_t n) { return (n + 15) & ~UINT64_C(15); }
/* The place in the table of symbols of what a link calls: a function, a routine
   of this text, or what the linker has to find. */
static uint32_t symbol_of(const Text *t, uint32_t target, uint32_t named,
                          uint32_t globals, const uint32_t rank[ROUTINES],
                          const uint32_t called[NETX_CALLS]) {
  const uint32_t external = LINK_EXTERNAL(0) - target;
  if (target < t->nf)
    return target + 1;
  return is_external_netx(external) ? t->nf + 1 + named + globals +
                                          called[external - EXTERNAL_NETX_BIND]
                                    : t->nf + 1 + rank[UINT32_MAX - target];
}
static bool flush_syms(uint64_t *rows, uint32_t *count, unsigned char **at,
                       unsigned char *limit) {
  if (!*count)
    return true;
  const uint32_t need = *count * SYM;
  if ((size_t)(limit - *at) < need)
    return false;
  uint64_t made = 0;
  ASK(made, elf_object_syms, rows, *count * 5, *at, need);
  if (made != need)
    return false;
  *at += made;
  *count = 0;
  return true;
}
static bool push_sym(uint64_t *rows, uint32_t *count, unsigned char **at,
                     unsigned char *limit, uint32_t name, unsigned info,
                     uint32_t value, uint32_t size) {
  uint64_t *r = &rows[*count * 5];
  r[0] = name;
  r[1] = info;
  r[2] = info && info != UNDEFINED ? TEXT : 0;
  r[3] = value;
  r[4] = size;
  (*count)++;
  return *count < ELF_BATCH || flush_syms(rows, count, at, limit);
}
bool write_elf(const Text *t, unsigned char **out, size_t *size) {
  static const char entry[] = "_start", stem[] = "ery_f";
  enum { STEM = sizeof stem - 1 };
  const uint32_t globals = t->nexported ? t->nexported : 1;
  uint64_t strings = 1 + (t->nexported ? 0 : sizeof entry);
  for (uint32_t k = 0; k < t->nexported; k++) {
    const Span name = t->p->f[t->exported[k]].name;
    strings += EXPORT_PREFIX + name.end - name.start + 1;
  }
  uint32_t named = 0, have[ROUTINES], rank[ROUTINES] = {0};
  for (uint32_t k = 0; k < ROUTINES; k++)
    if (t->routine[k]) {
      strings += strlen(routine_name[k]) + 1;
      rank[k] = named;
      have[named++] = k;
    }
  for (uint32_t k = 0; k < t->nf; k++)
    strings += STEM + digits(k) + 1;
  uint32_t called[NETX_CALLS] = {0};
  const char *outside[NETX_CALLS];
  const uint32_t undefined = netx_called(t, called, outside);
  for (uint32_t k = 0; k < undefined; k++)
    strings += strlen(outside[k]) + 1;
  const uint64_t symbols = (uint64_t)t->nf + named + 1 + globals + undefined,
                 links = (uint64_t)t->nlinks * RELA;
  const uint64_t text_at = EHDR, links_at = aligned(text_at + t->size),
                 symbols_at = aligned(links_at + links),
                 strings_at = symbols_at + symbols * SYM,
                 names_at = strings_at + strings,
                 table_at = aligned(names_at + sizeof names),
                 whole = table_at + SECTIONS * SHDR;
  if (whole > SIZE_MAX)
    return false;
  unsigned char *bytes = calloc(1, (size_t)whole);
  if (!bytes)
    return false;
  uint64_t made = 0;
  ASK(made, elf_object_header, table_at, SECTIONS, NAMES, bytes, EHDR);
  if (made != EHDR) {
    free(bytes);
    return false;
  }
  memcpy(bytes + text_at, t->text, t->size);
  uint64_t rows[ELF_BATCH * 5];
  unsigned char *cursor = bytes + links_at;
  for (uint32_t k = 0; k < t->nlinks;) {
    const uint32_t some = t->nlinks - k < ELF_BATCH ? t->nlinks - k : ELF_BATCH;
    for (uint32_t j = 0; j < some; j++) {
      const Link *l = &t->links[k + j];
      rows[3 * j] = l->at;
      rows[3 * j + 1] = symbol_of(t, l->target, named, globals, rank, called);
      rows[3 * j + 2] = R_X86_64_PLT32;
    }
    const uint32_t need = some * RELA;
    made = 0;
    ASK(made, elf_object_relas, rows, some * 3, cursor, need);
    if (made != need) {
      free(bytes);
      return false;
    }
    cursor += made;
    k += some;
  }
  cursor = bytes + symbols_at;
  unsigned char *sym_limit = bytes + strings_at;
  uint32_t buffered = 0, name = 1;
  char *text = (char *)bytes + strings_at;
  bool ok = push_sym(rows, &buffered, &cursor, sym_limit, 0, 0, 0, 0);
  for (uint32_t k = 0; ok && k < t->nf; k++) {
    ok = push_sym(rows, &buffered, &cursor, sym_limit, name, 0x02, t->start[k],
                  t->end[k] - t->start[k]);
    memcpy(text + name, stem, STEM);
    name += STEM + write_number(text + name + STEM, k) + 1;
  }
  for (uint32_t k = 0; ok && k < named; k++) {
    const uint32_t past = k + 1 < named ? t->routine[have[k + 1]] : t->size,
                   start = t->routine[have[k]];
    const size_t n = strlen(routine_name[have[k]]) + 1;
    ok = push_sym(rows, &buffered, &cursor, sym_limit, name, 0x02, start,
                  past - start);
    memcpy(text + name, routine_name[have[k]], n);
    name += (uint32_t)n;
  }
  for (uint32_t k = 0; ok && k < t->nexported; k++) {
    const Span at = t->p->f[t->exported[k]].name;
    const uint32_t start = t->start[t->nf + k];
    ok = push_sym(rows, &buffered, &cursor, sym_limit, name, 0x12, start,
                  t->end[t->nf + k] - start);
    memcpy(text + name, stem, EXPORT_PREFIX);
    memcpy(text + name + EXPORT_PREFIX, t->source + at.start,
           at.end - at.start);
    name += EXPORT_PREFIX + at.end - at.start + 1;
  }
  if (ok && !t->nexported) {
    ok = push_sym(rows, &buffered, &cursor, sym_limit, name, 0x12, t->entry,
                  t->routine[ROUTINE_TRAP] - t->entry);
    memcpy(text + name, entry, sizeof entry);
    name += sizeof entry;
  }
  for (uint32_t k = 0; ok && k < undefined; k++) {
    const size_t n = strlen(outside[k]) + 1;
    ok = push_sym(rows, &buffered, &cursor, sym_limit, name, UNDEFINED, 0, 0);
    memcpy(text + name, outside[k], n);
    name += (uint32_t)n;
  }
  if (!ok || !flush_syms(rows, &buffered, &cursor, sym_limit)) {
    free(bytes);
    return false;
  }
  memcpy(bytes + names_at, names, sizeof names);
  const uint64_t sections[SECTIONS * 9] = {
      0,             0, 0,    0,          0,             0,         0,          0,    0,
      NAME_TEXT,     1, 6,    text_at,    t->size,       0,         0,          16,   0,
      NAME_RELA,     4, 0x40, links_at,   links,         SYMBOLS,   TEXT,       8,    RELA,
      NAME_SYMTAB,   2, 0,    symbols_at, symbols * SYM, STRINGS,
      (uint32_t)symbols - globals - undefined,             8,         SYM,
      NAME_STRTAB,   3, 0,    strings_at, strings,       0,         0,          1,    0,
      NAME_SHSTRTAB, 3, 0,    names_at,   sizeof names,  0,         0,          1,    0,
      NAME_NOTE,     1, 0,    table_at,   0,             0,         0,          1,    0};
  made = 0;
  ASK(made, elf_object_sections, sections, SECTIONS * 9, bytes + table_at,
      SECTIONS * SHDR);
  if (made != SECTIONS * SHDR) {
    free(bytes);
    return false;
  }
  *out = bytes;
  *size = (size_t)whole;
  return true;
}
