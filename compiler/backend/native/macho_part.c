/* Mach-O relocatable object writer backed by tooling/erydan/macho_object.ery.
   `stage` links macho.c, the C reference, which says what the file is;
   `ery_self` links this file and the compiled macho_object part with no C
   fallback. Here are the counts, the symbols in their order and their names.
   Every record and offset of the file is the part's. Each function of it gives
   how many bytes or values it wrote, len(out) + 1 if `out` is too small and
   len(out) + 2 for a request that no file can hold; macho_layout gives 0. The
   witness verifies the file against the accepted text and links. */
#include "backend/native/native.h"
#include <stdlib.h>
#include <string.h>
#ifdef ERYDAN_NATIVE_PARTS
#include "macho_object_part.h"
#include "part.h"
#define ASK(result, name, ...) ran(ery_##name(__VA_ARGS__, &(result)))
#else
#include "macho_object_part.c"
#define ASK(result, name, ...) (result) = erydan_##name(__VA_ARGS__)
#endif
enum { TOP = 312, RELOCATION = 8, SYMBOL = 16, MACHO_BATCH = 256 };
static const char *const system_name[EXTERNALS] = {
    [EXTERNAL_READ] = "_read",
    [EXTERNAL_WRITE] = "_write",
    [EXTERNAL_CLOSE] = "_close",
    [EXTERNAL_EXIT] = "__exit",
    [EXTERNAL_ERRNO] = "___error",
    [EXTERNAL_SIGACTION] = "_sigaction",
    [EXTERNAL_MMAP] = "_mmap",
    [EXTERNAL_MUNMAP] = "_munmap",
    [EXTERNAL_OPENAT] = "_openat",
    [EXTERNAL_FSTAT] = "_fstat$INODE64",
    [EXTERNAL_CLOCK] = "_clock_gettime",
    [EXTERNAL_FCNTL] = "_fcntl",
    [EXTERNAL_SOCKET] = "_socket",
    [EXTERNAL_ACCEPT] = "_accept",
    [EXTERNAL_SETSOCKOPT] = "_setsockopt",
    [EXTERNAL_BIND] = "_bind",
    [EXTERNAL_LISTEN] = "_listen",
    [EXTERNAL_GETSOCKNAME] = "_getsockname",
    [EXTERNAL_CONNECT] = "_connect",
    [EXTERNAL_POLL] = "_poll",
    [EXTERNAL_GETSOCKOPT] = "_getsockopt",
    [EXTERNAL_KQUEUE] = "_kqueue",
    [EXTERNAL_KEVENT] = "_kevent",
    [EXTERNAL_NETX_BIND] = "_ery_netx_bind",
    [EXTERNAL_NETX_CONNECT] = "_ery_netx_connect",
    [EXTERNAL_NETX_ACCEPT] = "_ery_netx_accept",
    [EXTERNAL_NETX_RECV] = "_ery_netx_recv",
    [EXTERNAL_NETX_SEND] = "_ery_netx_send",
    [EXTERNAL_NETX_WAIT] = "_ery_netx_wait",
    [EXTERNAL_NETX_CTL] = "_ery_netx_ctl",
    [EXTERNAL_NETX_TLS_CONFIG] = "_ery_netx_tls_config",
    [EXTERNAL_NETX_RESOLVE] = "_ery_netx_resolve",
    [EXTERNAL_FLOCK] = "_flock",
    [EXTERNAL_FSYNC] = "_fsync",
    [EXTERNAL_UNLINKAT] = "_unlinkat",
    [EXTERNAL_RENAMEAT] = "_renameat",
    [EXTERNAL_GETENTROPY] = "_getentropy",
    [EXTERNAL_ENVIRON] = "__NSGetEnviron"};
static const char process[] = "_main", stem[] = "_ery_", local[] = "_ery_f";
/* One function has two forms on x86-64, and the older one is not wanted. */
static const char *name_of(uint32_t external, bool arm64) {
  return external == EXTERNAL_FSTAT && arm64 ? "_fstat" : system_name[external];
}
enum { STEM = sizeof stem - 1, LOCAL = sizeof local - 1 };
_Static_assert(STEM == EXPORT_PREFIX + 1, "ery_ as C has it on macOS");
typedef struct {
  uint64_t rows[MACHO_BATCH * 4];
  uint32_t count;
  uint64_t strings;
  unsigned char *at, *limit;
} Symbols;
static bool flush(Symbols *s) {
  if (!s->count)
    return true;
  const uint64_t need = (uint64_t)s->count * SYMBOL;
  if ((uint64_t)(s->limit - s->at) < need)
    return false;
  uint64_t made = 0;
  ASK(made, macho_symbols, s->rows, s->count * 4, s->strings, s->at,
      (size_t)need);
  if (made != need)
    return false;
  s->at += made;
  s->count = 0;
  return true;
}
/* One in the section: 0x0e for this file alone, 0x0f for all. From elsewhere it
   is 0x01, in no section. */
static bool symbol(Symbols *s, uint32_t name, unsigned type, unsigned section,
                   uint32_t value) {
  uint64_t *r = &s->rows[s->count * 4];
  r[0] = name;
  r[1] = type;
  r[2] = section;
  r[3] = value;
  return ++s->count < MACHO_BATCH || flush(s);
}
bool write_macho(const Text *t, unsigned char **out, size_t *size) {
  const bool arm64 = t->isa == ISA_AARCH64;
  const uint8_t machine = arm64 ? 1 : 0; /* a part takes no bool */
  uint32_t rank[EXTERNALS] = {0}, relocations = 0, undefined = 0;
  bool used[EXTERNALS] = {false};
  for (uint32_t k = 0; k < t->nlinks; k++) {
    const uint32_t external = LINK_EXTERNAL(0) - t->links[k].target;
    if (external < EXTERNALS) {
      used[external] = true;
      relocations++;
    }
  }
  const uint32_t defined = t->nexported ? t->nexported : 1;
  uint32_t locals = t->nf; /* every function, then the routines there are */
  uint64_t strings = 1 + (t->nexported ? 0 : sizeof process);
  for (uint32_t k = 0; k < t->nexported; k++) {
    const Span name = t->p->f[t->exported[k]].name;
    strings += STEM + name.end - name.start + 1;
  }
  for (uint32_t k = 0; k < t->nf; k++)
    strings += LOCAL + digits(k) + 1;
  for (uint32_t k = 0; k < ROUTINES; k++)
    if (t->routine[k]) {
      strings += 1 + strlen(routine_name[k]) + 1;
      locals++;
    }
  for (uint32_t k = 0; k < EXTERNALS; k++)
    if (used[k]) {
      rank[k] = locals + defined + undefined++;
      strings += strlen(name_of(k, arm64)) + 1;
    }
  const uint64_t symbols = (uint64_t)locals + defined + undefined;
  uint64_t at[5], made = 0;
  ASK(made, macho_layout, t->size, relocations, symbols, strings, at, 5);
  if (made != 5 || at[4] > SIZE_MAX)
    return false;
  unsigned char *bytes = calloc(1, (size_t)at[4]);
  if (!bytes)
    return false;
  const uint64_t counts[5] = {relocations, locals, defined, undefined, strings};
  made = 0;
  ASK(made, macho_header, machine, t->size, counts, 5, at, 5, bytes, TOP);
  if (made != TOP)
    goto refused;
  unsigned char *code = bytes + at[0];
  memcpy(code, t->text, t->size);
  uint64_t rows[MACHO_BATCH * 2];
  unsigned char *cursor = bytes + at[1];
  uint32_t buffered = 0, written = 0;
  for (uint32_t k = 0; k < t->nlinks; k++) {
    const Link *l = &t->links[k];
    const uint32_t external = LINK_EXTERNAL(0) - l->target;
    if (external < EXTERNALS) {
      rows[2 * buffered] = l->at;
      rows[2 * buffered + 1] = rank[external];
      buffered++;
      written++;
    } else {
      const uint32_t to = l->target < t->nf
                              ? t->start[l->target]
                              : t->routine[UINT32_MAX - l->target];
      if (l->at > t->size || t->size - l->at < 4)
        goto refused;
      made = 0;
      ASK(made, macho_call, machine, l->at, to, t->size, code + l->at, 4);
      if (made != 4)
        goto refused;
    }
    if (buffered == MACHO_BATCH || (buffered && written == relocations)) {
      const uint32_t need = buffered * RELOCATION;
      made = 0;
      ASK(made, macho_relocations, rows, buffered * 2, t->size, symbols, cursor,
          need);
      if (made != need)
        goto refused;
      cursor += made;
      buffered = 0;
    }
  }
  Symbols s;
  s.count = 0;
  s.strings = strings;
  s.at = bytes + at[2];
  s.limit = bytes + at[3];
  char *text = (char *)bytes + at[3];
  uint32_t name = 1;
  bool ok = true;
  for (uint32_t k = 0; ok && k < t->nf; k++) {
    ok = symbol(&s, name, 0x0e, 1, t->start[k]);
    memcpy(text + name, local, LOCAL);
    name += LOCAL + write_number(text + name + LOCAL, k) + 1;
  }
  for (uint32_t k = 0; ok && k < ROUTINES; k++)
    if (t->routine[k]) {
      const size_t n = strlen(routine_name[k]) + 1;
      ok = symbol(&s, name, 0x0e, 1, t->routine[k]);
      text[name] = '_';
      memcpy(text + name + 1, routine_name[k], n);
      name += 1 + (uint32_t)n;
    }
  for (uint32_t k = 0; ok && k < defined; k++) {
    ok = symbol(&s, name, 0x0f, 1,
                t->nexported ? t->start[t->nf + k] : t->entry);
    if (!t->nexported) {
      memcpy(text + name, process, sizeof process);
      name += sizeof process;
      continue;
    }
    const Span span = t->p->f[t->exported[k]].name;
    memcpy(text + name, stem, STEM);
    memcpy(text + name + STEM, t->source + span.start, span.end - span.start);
    name += STEM + span.end - span.start + 1;
  }
  for (uint32_t k = 0; ok && k < EXTERNALS; k++) {
    if (!used[k])
      continue;
    const char *system = name_of(k, arm64);
    const size_t n = strlen(system) + 1;
    ok = symbol(&s, name, 0x01, 0, 0);
    memcpy(text + name, system, n);
    name += (uint32_t)n;
  }
  if (!ok || !flush(&s))
    goto refused;
  *out = bytes;
  *size = (size_t)at[4];
  return true;
refused:
  free(bytes);
  return false;
}
