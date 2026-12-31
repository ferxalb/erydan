/* Machine instructions to bytes, always in the shortest form, and the distances
   between them. Calls keep a distance of 0 and a link. */
#include "backend/native/x64/x64.h"
#include <string.h>
typedef struct {
  unsigned char *at;
  uint32_t n;
} Bytes;
static void byte(Bytes *b, unsigned v) { b->at[b->n++] = (unsigned char)v; }
static void wide(Bytes *b, uint64_t v, unsigned bytes) {
  for (unsigned k = 0; k < bytes; k++)
    byte(b, (unsigned)(v >> (8 * k)) & 0xff);
}
static bool small(uint64_t v) { return v + 128 < 256; }
/* A division in 64 bits takes several times as long as one in 32 on many
   processors, whatever the operands are, and most of them are small. */
static const unsigned char shortest[SHORTEST_BYTES] = {
    0x48, 0x89, 0xc2,       /* mov rdx, rax */
    0x48, 0x09, 0xca,       /* or rdx, rcx */
    0x48, 0xc1, 0xea, 0x20, /* shr rdx, 32 */
    0x75, 0x04,             /* jne to the long one. Otherwise rdx is 0 */
    0xf7, 0xf1,             /* div ecx */
    0xeb, 0x05,             /* jmp past the long one */
    0x31, 0xd2,             /* xor edx, edx */
    0x48, 0xf7, 0xf1};      /* div rcx */
/* The operations that are many instructions, and the bytes of each. */
static const unsigned char *fixed(const Selection *s, const Machine *m,
                                  uint16_t *bytes) {
  static const struct {
    const unsigned char *at;
    uint16_t bytes;
  } one[] = {[M_SHORTEST] = {shortest, SHORTEST_BYTES},
             [M_PUT] = {x64_bulk, BULK_BYTES},
             [M_FIND] = {x64_find, BULK_FIND_BYTES},
             [M_COUNT] = {x64_count, BULK_COUNT_BYTES},
             [M_EQ] = {x64_eq, BULK_EQ_BYTES},
             [M_PREFIX] = {x64_prefix, BULK_PREFIX_BYTES},
             [M_WORDS] = {x64_words, BULK_WORDS_BYTES},
             [M_PAIR] = {x64_pair, BULK_PAIR_BYTES}};
  if (m->op == M_WIDE) {
    *bytes = (uint16_t)s->w->wide[m->label].size;
    return s->w->wide[m->label].bytes;
  }
  if (m->op >= sizeof one / sizeof *one || !one[m->op].at)
    return NULL;
  *bytes = one[m->op].bytes;
  return one[m->op].at;
}
/* All but the jumps, whose length is not known yet. What lies between two
   fixed sequences goes to the encoder at once. */
static bool draft(const Selection *s, uint32_t *size) {
  const uint32_t room = s->room * FORM_BYTES;
  uint32_t at = 0;
  for (uint32_t k = 0; k < s->n;) {
    uint16_t bytes = 0;
    const unsigned char *known = fixed(s, &s->code[k], &bytes);
    if (known) {
      if (bytes > room - at)
        return false;
      memcpy(s->draft + at, known, bytes);
      s->code[k++].length = bytes;
      at += bytes;
      continue;
    }
    uint32_t n = 1, made = 0;
    while (k + n < s->n && !fixed(s, &s->code[k + n], &bytes))
      n++;
    if (!x64_form(&s->code[k], n, s->draft + at, room - at, &made))
      return false;
    at += made;
    k += n;
  }
  *size = at;
  return true;
}
enum { SHORT = 2, ROUNDS = 8 };
static uint32_t far_length(const Machine *m) { return m->cc == ALWAYS ? 5 : 6; }
/* Offsets of every label for the lengths there are. Returns the whole size. */
static uint32_t settle(const Selection *s) {
  uint32_t at = 0;
  for (uint32_t k = 0; k < s->n; k++)
    if (s->code[k].op == M_LABEL)
      s->label[s->code[k].label] = at;
    else
      at += s->code[k].length;
  return at;
}
/* Every jump starts short and grows if it must. A longer one can only push
   others apart, so none ever shrinks. After a few rounds the rest are made long
   at once, which bounds the work and is always right. */
static uint32_t relax(const Selection *s) {
  uint32_t size = settle(s);
  for (unsigned round = 0;; round++) {
    bool grown = false;
    uint32_t at = 0;
    for (uint32_t k = 0; k < s->n; k++) {
      Machine *m = &s->code[k];
      if (m->op == M_LABEL)
        continue;
      at += m->length;
      if (m->op != M_JUMP || m->length != SHORT)
        continue;
      if (small((uint64_t)s->label[m->label] - at) && round < ROUNDS)
        continue;
      m->length = (unsigned char)far_length(m);
      grown = true;
    }
    if (!grown)
      return size;
    size = settle(s);
  }
}
bool x64_encode(const Selection *s, Work *w, Code *c) {
  uint32_t drafted = 0, calls = 0;
  if (!draft(s, &drafted))
    return false;
  for (uint32_t k = 0; k < s->n; k++) {
    if (s->code[k].op == M_JUMP)
      s->code[k].length = SHORT;
    calls += s->code[k].op == M_CALL;
  }
  uint32_t size = relax(s), end = 0;
  if (!code_reserve(c, size, calls))
    return false;
  /* The draft again, with the jumps in their places. */
  const unsigned char *from = s->draft;
  uint32_t copied = 0;
  Bytes b = {c->text + c->size, 0};
  for (uint32_t k = 0; k < s->n; k++) {
    const Machine *m = &s->code[k];
    if (m->op == M_LABEL)
      continue;
    end += m->length;
    if (m->op == M_JUMP) {
      uint64_t distance = (uint64_t)s->label[m->label] - end;
      b.n = end - m->length;
      memcpy(b.at + copied, from, b.n - copied);
      from += b.n - copied;
      copied = end;
      if (m->length == SHORT)
        byte(&b, m->cc == ALWAYS ? 0xebu : 0x70u | m->cc);
      else if (m->cc == ALWAYS)
        byte(&b, 0xe9);
      else {
        byte(&b, 0x0f);
        byte(&b, 0x80 | m->cc);
      }
      wide(&b, distance, m->length == SHORT ? 1 : 4);
    }
    if (m->op == M_WIDE)
      w->widened[m->label].at = end - m->length;
    if (m->op == M_CALL)
      c->links[c->nlinks++] = (Link){c->size + end - 4, m->label};
  }
  memcpy(b.at + copied, from, end - copied);
  c->size += size;
  for (uint32_t k = 0; k < w->blocks; k++)
    w->offset[k] = s->label[w->turn[k]];
  w->offset[w->blocks] = s->label[w->blocks + s->trap_room];
  return true;
}
