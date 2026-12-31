/* The encoder of form.c in Erydan: tooling/erydan/x64_form.ery. `stage` makes
   it with form.c, so what has this file has not that one, and nothing chooses
   between them while it runs. What it wrote is read back by the witness like
   the bytes of the other. */
#include "backend/native/x64/x64.h"
#ifdef ERYDAN_NATIVE_PARTS
#include "x64_form_part.h"
#include "part.h"
#define ASK(result, name, ...) ran(ery_##name(__VA_ARGS__, &(result)))
#else
#include "x64_form_part.c"
#define ASK(result, name, ...) (result) = erydan_##name(__VA_ARGS__)
#endif
enum { ONE = 4, AT_ONCE = 512, NOTHING = 30, NO_FORM = 255 };
/* Op of x64_form.ery. An operation that is not here is refused there. */
static unsigned number(unsigned op) {
  static const unsigned char of[M_LABEL + 1] = {
      [M_ADD] = 1,         [M_OR] = 2,          [M_AND] = 3,
      [M_SUB] = 4,         [M_XOR] = 5,         [M_CMP] = 6,
      [M_TEST] = 7,        [M_IMUL] = 8,        [M_IMUL3] = 9,
      [M_MUL] = 10,        [M_IDIV] = 11,       [M_NEG] = 12,
      [M_NOT] = 13,        [M_CQO] = 14,        [M_SHL] = 15,
      [M_SHR] = 16,        [M_SAR] = 17,        [M_ROR] = 18,
      [M_SET] = 19,        [M_EXTEND] = 20,     [M_LEA] = 21,
      [M_STORE] = 22,      [M_FILL] = 23,       [M_COPY] = 24,
      [M_CALL] = 25,       [M_RET] = 26,        [M_PUSH] = 27,
      [M_POP] = 28,        [M_STOP] = 29,       [M_ADC] = 31,        [M_JUMP] = NOTHING,
      [M_LABEL] = NOTHING, [M_ENTER] = NOTHING, [M_LEAVE] = NOTHING};
  if (op == M_MOV)
    return 0;
  return op <= M_LABEL && of[op] ? of[op] : NO_FORM;
}
/* A place in 14 bits, and beside it what lies behind the register or is the
   number. */
static uint64_t place(const Operand *o, uint64_t *value) {
  enum { REGISTER_KIND, FRAME_KIND, NUMBER_KIND, MEMORY_KIND };
  *value = 0;
  switch (o->kind) {
  case REGISTER:
    return REGISTER_KIND | o->reg << 2;
  case STACK:
    *value = o->offset;
    return FRAME_KIND | RSP << 2;
  case MEMORY:
    *value = (uint64_t)(int64_t)o->memory.distance;
    return MEMORY_KIND | (uint64_t)o->memory.base << 2 |
           (uint64_t)(o->memory.scale ? o->memory.index : 0) << 6 |
           (uint64_t)o->memory.scale << 10;
  case NUMBER:
    *value = o->value;
    return NUMBER_KIND;
  case AREA: /* is made MEMORY before it gets here */
    break;
  }
  return NUMBER_KIND;
}
bool x64_form(Machine *m, uint32_t n, unsigned char *out, uint32_t room,
              uint32_t *size) {
  uint64_t table[ONE * AT_ONCE];
  uint32_t at = 0;
  for (uint32_t k = 0; k < n;) {
    const uint32_t some = n - k < AT_ONCE ? n - k : AT_ONCE;
    for (uint32_t j = 0; j < some; j++) {
      const Machine *one = &m[k + j];
      uint64_t *row = &table[ONE * j];
      const uint64_t to = place(&one->to, &row[1]),
                     from = place(&one->from, &row[2]);
      row[0] = number(one->op) | (one->half ? 0u : 8u) << 8 |
               (one->sign ? 1u : 0u) << 12 | (one->bytes & 15u) << 13 |
               (one->cc & 15u) << 17 | to << 32 | from << 48;
      row[3] = one->value;
    }
    /* No more than these can take, and no more than there is. */
    const uint32_t left = room - at,
                   most = left < some * FORM_BYTES ? left : some * FORM_BYTES;
    uint64_t made = 0;
    ASK(made, x64_form, table, ONE * some, out + at, most);
    if (made > most)
      return false;
    for (uint32_t j = 0; j < some; j++)
      m[k + j].length = (uint16_t)table[ONE * j];
    at += (uint32_t)made;
    k += some;
  }
  *size = at;
  return true;
}
