/* The encoder of x86-64 in Erydan against the one in C. Both get every
   operation with every register, form of an address and size, and with
   constants and distances on both sides of where an encoding becomes longer.
   Bytes and lengths have to be the same, alone and many at once, and the
   decoder of the witness, which shares nothing with either, has to read the
   operands that were asked for. Neither writes past its room. */
#include "backend/native/x64/x64.h"
/* The same name in both files: here the second has one of its own. */
#define x64_form form_erydan
bool x64_form(Machine *, uint32_t n, unsigned char *out, uint32_t room,
              uint32_t *size);
#include "backend/native/x64/form_part.c"
#undef x64_form
#include "backend/check/decode.h"
#include <string.h>
static unsigned long held, read_back;
static Machine many[3000];
static uint32_t gathered;
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s (op %u, to %u %u, from %u %u)\n",    \
              __LINE__, #x, m.op, m.to.kind, m.to.reg, m.from.kind,            \
              m.from.reg);                                                     \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
static void together(void) {
  static unsigned char a[sizeof many / sizeof *many * FORM_BYTES], b[sizeof a];
  static Machine other[sizeof many / sizeof *many];
  const Machine m = many[0];
  uint32_t left = 0, right = 0;
  memcpy(other, many, sizeof other);
  memset(a, 0xa5, sizeof a);
  memset(b, 0xa5, sizeof b);
  REQUIRE(x64_form(many, gathered, a, sizeof a, &left));
  REQUIRE(form_erydan(other, gathered, b, sizeof b, &right));
  REQUIRE(left == right && !memcmp(a, b, sizeof a));
  for (uint32_t k = 0; k < gathered; k++)
    REQUIRE(many[k].length == other[k].length);
  if (left) /* one byte less is not enough, and is not passed either */
    REQUIRE(!form_erydan(other, gathered, b, right - 1, &right));
  gathered = 0;
}
static bool same(const Operand *o, const Where *w) {
  switch (o->kind) {
  case REGISTER:
    return w->at == AT_REG && w->reg == o->reg;
  case STACK:
    return w->at == AT_STACK && w->offset == (int32_t)o->offset;
  case NUMBER:
    return w->at == AT_VALUE && w->value == o->value;
  case MEMORY:
    if (o->memory.base == RSP && !o->memory.scale)
      return w->at == AT_STACK && w->offset == o->memory.distance;
    return w->at == AT_MEMORY && w->reg == o->memory.base &&
           w->offset == o->memory.distance && w->scale == o->memory.scale &&
           (!w->scale || w->index == o->memory.index);
  case AREA:
    break;
  }
  return false;
}
/* `op` of the decoder, or 0 for what it does not take in this form. */
static void one(Machine m, DecodedOp op) {
  unsigned char a[FORM_BYTES + 1], b[FORM_BYTES + 1];
  uint32_t left = 0, right = 0;
  Machine other = m;
  memset(a, 0xa5, sizeof a);
  memset(b, 0xa5, sizeof b);
  REQUIRE(x64_form(&m, 1, a, FORM_BYTES, &left));
  REQUIRE(form_erydan(&other, 1, b, FORM_BYTES, &right));
  REQUIRE(left == right && m.length == other.length && m.length == left);
  REQUIRE(!memcmp(a, b, sizeof a));
  held++;
  if (op) {
    Decoded d = {0};
    REQUIRE(decode(b, right, &d) == right && d.op == op);
    if (op != D_CQO && op != D_FILL && op != D_COPY && op != D_CALL &&
        op != D_RET && op != D_INT3) {
      const Where *with = op == D_IMUL ? &d.c : &d.b;
      REQUIRE(same(&m.to, &d.a));
      if (op == D_MOV || op == D_EXT || op == D_STORE || op == D_LEA ||
          op == D_IMUL || (op >= D_ADD && op <= D_CMP))
        REQUIRE(same(&m.from, m.op == M_IMUL3 ? &d.b : with));
      if (m.op == M_IMUL3)
        REQUIRE(d.c.at == AT_VALUE && d.c.value == m.value);
      if (op == D_SETCC)
        REQUIRE(d.cc == m.cc);
      if (op == D_EXT)
        REQUIRE(d.bytes == m.bytes && d.sign == m.sign);
    }
    read_back++;
  }
  many[gathered++] = m;
  if (gathered == sizeof many / sizeof *many)
    together();
}
static Operand in(unsigned r) { return (Operand){.kind = REGISTER, .reg = r}; }
static Operand constant_of(uint64_t v) {
  return (Operand){.kind = NUMBER, .value = v};
}
static const uint64_t numbers[] = {1,
                                   2,
                                   127,
                                   128,
                                   255,
                                   256,
                                   INT32_MAX,
                                   (uint64_t)INT32_MAX + 1,
                                   UINT32_MAX,
                                   (uint64_t)UINT32_MAX + 1,
                                   UINT64_C(1) << 63,
                                   UINT64_MAX,
                                   (uint64_t)-127,
                                   (uint64_t)-128,
                                   (uint64_t)-129,
                                   UINT64_MAX - INT32_MAX,
                                   UINT64_MAX - INT32_MAX - 1};
enum { NUMBERS = sizeof numbers / sizeof *numbers, PLACES = 16 * 16 * 40 };
static bool fits32(uint64_t v) { return v + 0x80000000u <= UINT32_MAX; }
static Operand memories[PLACES];
static unsigned addresses;
static void addressed(void) {
  static const int32_t distance[] = {0,   1,    8,         127,       -1,
                                     128, -128, INT32_MAX, INT32_MIN, -129};
  static const unsigned char scale[] = {0, 1, 2, 4, 8};
  for (unsigned k = 0; k < 8; k++) {
    static const uint32_t offset[] = {0,   8,   120,  127,
                                      128, 136, 4096, INT32_MAX};
    memories[addresses++] = (Operand){.kind = STACK, .offset = offset[k]};
  }
  for (unsigned base = 0; base < 16; base++)
    for (unsigned index = 0; index < 16; index++)
      for (unsigned s = 0; s < 5; s++) {
        if (scale[s] ? index == RSP : index)
          continue;
        /* Every pair with one distance, and every distance with some. */
        for (unsigned d = 0; d < 10; d++)
          if (d == (base + index) % 10 || index == 13 || !scale[s])
            memories[addresses++] =
                (Operand){.kind = MEMORY,
                          .memory = {(unsigned char)base, (unsigned char)index,
                                     scale[s], distance[d]}};
      }
}
static void on(unsigned r) {
  static const struct {
    MachineOp op;
    DecodedOp as;
  } two[] = {{M_ADD, D_ADD}, {M_OR, D_OR},   {M_AND, D_AND},
             {M_SUB, D_SUB}, {M_XOR, D_XOR}, {M_CMP, D_CMP}},
    alone[] = {{M_MUL, D_MUL}, {M_IDIV, D_IDIV}, {M_NEG, D_NEG}, {M_NOT, D_NOT},
               {M_TEST, 0},    {M_PUSH, D_PUSH}, {M_POP, D_POP}},
    moved[] = {{M_SHL, D_SHL}, {M_SHR, D_SHR}, {M_SAR, D_SAR}};
  const Operand to = in(r);
  for (unsigned k = 0; k < 7; k++) {
    one((Machine){.op = (unsigned char)alone[k].op, .to = to}, alone[k].as);
    one((Machine){.op = (unsigned char)alone[k].op, .to = to, .half = true}, 0);
  }
  for (unsigned cc = 0; cc < 16; cc++)
    one((Machine){.op = M_SET, .to = to, .cc = (unsigned char)cc}, D_SETCC);
  for (unsigned k = 0; k < 3; k++) {
    one((Machine){.op = (unsigned char)moved[k].op, .to = to, .from = in(RCX)},
        moved[k].as);
    for (unsigned by = 1; by < 64; by++)
      one((Machine){.op = (unsigned char)moved[k].op,
                    .to = to,
                    .from = constant_of(by)},
          moved[k].as);
  }
  for (unsigned by = 1; by < 32; by++)
    one((Machine){.op = M_ROR, .to = to, .from = constant_of(by)}, D_ROR);
  one((Machine){.op = M_ADC, .to = to, .from = constant_of(0)}, D_ADC);
  one((Machine){.op = M_ADC, .to = to, .from = constant_of(1)}, 0);
  one((Machine){.op = M_MOV, .to = to, .from = constant_of(0)}, 0);
  for (unsigned n = 0; n < NUMBERS; n++) {
    const Operand v = constant_of(numbers[n]);
    one((Machine){.op = M_MOV, .to = to, .from = v}, D_MOV);
    if (!fits32(numbers[n]))
      continue;
    for (unsigned k = 0; k < 6; k++) {
      one((Machine){.op = (unsigned char)two[k].op, .to = to, .from = v},
          two[k].as);
      one((Machine){.op = (unsigned char)two[k].op,
                    .to = to,
                    .from = v,
                    .half = true},
          0);
    }
    for (unsigned from = 0; from < 16; from++)
      one(
          (Machine){
              .op = M_IMUL3, .to = to, .from = in(from), .value = numbers[n]},
          D_IMUL);
  }
  for (unsigned k = 0; k < 16 + addresses; k++) {
    const Operand from = k < 16 ? in(k) : memories[k - 16];
    if (k >= 16)
      one((Machine){.op = M_LEA, .to = to, .from = from}, D_LEA);
    one((Machine){.op = M_MOV, .to = to, .from = from}, D_MOV);
    one((Machine){.op = M_IMUL, .to = to, .from = from},
        from.kind == MEMORY ? 0 : D_IMUL);
    for (unsigned j = 0; j < 6; j++) {
      one((Machine){.op = (unsigned char)two[j].op, .to = to, .from = from},
          from.kind == MEMORY || (two[j].op == M_XOR && k == r)
              ? 0 /* a register with itself is the constant 0, in 32 bits */
              : two[j].as);
      one((Machine){.op = (unsigned char)two[j].op,
                    .to = to,
                    .from = from,
                    .half = true},
          0);
    }
    for (unsigned bytes = 1; bytes <= 4; bytes *= 2)
      for (unsigned sign = 0; sign < 2; sign++)
        one((Machine){.op = M_EXTEND,
                      .to = to,
                      .from = from,
                      .bytes = (unsigned char)bytes,
                      .sign = sign},
            D_EXT);
    if (k < 16)
      continue;
    for (unsigned bytes = 1; bytes <= 8; bytes *= 2)
      one((Machine){.op = M_STORE,
                    .to = from,
                    .from = to,
                    .bytes = (unsigned char)bytes},
          bytes < 8 ? D_STORE : D_MOV);
  }
}
static void constants_into_memory(void) {
  for (unsigned k = 0; k < addresses; k++)
    for (unsigned n = 0; n < NUMBERS; n++)
      if (fits32(numbers[n]))
        for (unsigned bytes = 1; bytes <= 8; bytes *= 2)
          one((Machine){.op = M_STORE,
                        .to = memories[k],
                        .from = constant_of(numbers[n]),
                        .bytes = (unsigned char)bytes},
              0);
  for (unsigned k = 0; k < 8; k++) /* words of the frame */
    for (unsigned r = 0; r < 16 + NUMBERS; r++)
      if (r < 16 || fits32(numbers[r - 16]))
        one((Machine){.op = M_MOV,
                      .to = memories[k],
                      .from = r < 16 ? in(r) : constant_of(numbers[r - 16])},
            D_MOV);
}
/* What the encoder in Erydan has no form for is refused, not guessed at. */
static void refused(void) {
  static const Machine wrong[] = {
      {.op = M_FIND},
      {.op = M_SHORTEST},
      {.op = 200},
      {.op = M_LEA, .from = {.kind = NUMBER, .value = 1}},
      {.op = M_LEA, .from = {.kind = AREA, .offset = 8}}};
  for (unsigned k = 0; k < sizeof wrong / sizeof *wrong; k++) {
    unsigned char out[FORM_BYTES];
    uint32_t size = 0;
    Machine m = wrong[k];
    REQUIRE(!form_erydan(&m, 1, out, sizeof out, &size));
  }
}
int main(void) {
  addressed();
  static const struct {
    MachineOp op;
    DecodedOp as;
  } plain[] = {{M_CQO, D_CQO},   {M_FILL, D_FILL}, {M_COPY, D_COPY},
               {M_CALL, D_CALL}, {M_RET, D_RET},   {M_STOP, D_INT3},
               {M_JUMP, 0},      {M_LABEL, 0},     {M_ENTER, 0},
               {M_LEAVE, 0}};
  for (unsigned k = 0; k < sizeof plain / sizeof *plain; k++)
    one((Machine){.op = (unsigned char)plain[k].op}, plain[k].as);
  for (unsigned r = 0; r < 16; r++)
    on(r);
  constants_into_memory();
  if (gathered)
    together();
  refused();
  printf("instructions: %lu alike, %lu of them read back\n", held, read_back);
  return 0;
}
