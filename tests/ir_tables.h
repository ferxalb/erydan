#ifndef ERYDAN_TEST_IR_TABLES_H
#define ERYDAN_TEST_IR_TABLES_H
/* The large tables of an IR are outside the struct, so a test that changes a
   copy, or writes a program by hand, gives it tables of its own. An IR used
   here is zeroed before its first use and discarded with ir_discard. */
#include "ir/internal.h"
#include <stdlib.h>
#include <string.h>
static inline void *ir_table(unsigned n, size_t size) {
  void *t = calloc(n ? n : 1, size);
  if (!t)
    abort();
  return t;
}
/* Each table has exactly the room of its source, so a sanitizer sees a read
   past it. */
static inline void ir_copy(IR *to, const IR *from) {
  ir_discard(to);
  *to = *from;
#define COPY_TABLE(name)                                                       \
  to->name = ir_table(from->cap.name, sizeof *from->name);                     \
  if (from->cap.name)                                                          \
  memcpy(to->name, from->name, from->cap.name * sizeof *from->name)
  COPY_TABLE(f);
  COPY_TABLE(ins);
  COPY_TABLE(blocks);
  COPY_TABLE(slots);
  COPY_TABLE(operands);
#undef COPY_TABLE
}
/* An empty program with at least this much room, all zero. */
static inline void ir_blank(IR *r, unsigned ins, unsigned f, unsigned blocks,
                            unsigned slots, unsigned operands) {
  IR kept = *r;
  memset(r, 0, sizeof *r);
#define BLANK_TABLE(name)                                                      \
  r->cap.name = kept.cap.name;                                                 \
  r->name = kept.name;                                                         \
  if (r->cap.name < name) {                                                    \
    free(r->name);                                                             \
    r->name = ir_table(name, sizeof *r->name);                                 \
    r->cap.name = name;                                                        \
  } else if (r->cap.name)                                                      \
  memset(r->name, 0, r->cap.name * sizeof *r->name)
  BLANK_TABLE(f);
  BLANK_TABLE(ins);
  BLANK_TABLE(blocks);
  BLANK_TABLE(slots);
  BLANK_TABLE(operands);
#undef BLANK_TABLE
}
/* The refusals before a run that a changed opcode can bring into a program
   without streams: reading how many arguments there are and the clock take no
   operand, and closing a socket takes one loan. So do the time of day, and random
   bytes and a setting. */
static inline bool lacks_arguments(const Program *p, const Error *e) {
  return (e->code == 16 && uses_effect(p, EFFECT_ARGUMENTS)) ||
         (e->code == 17 && uses_network(p)) ||
         (e->code == 30 && uses_effect(p, EFFECT_ENTROPY)) ||
         (e->code == 31 && uses_effect(p, EFFECT_WALL_CLOCK)) ||
         (e->code == 32 && uses_effect(p, EFFECT_SETTING));
}
/* The C backend must refuse ambient operations without writing any output. */
static inline bool emits_or_refuses_ambient(const Program *p, FILE *sink) {
  bool ambient = false;
  for (unsigned j = 0; j < p->ir.count; j++) {
    const unsigned op = p->ir.ins[j].op;
    ambient |= op == ENTROPY || op == WALL_CLOCK || op == SETTING;
  }
  const bool emitted = emit_c(p, sink);
  return ambient ? !emitted && ftell(sink) == 0 : emitted;
}
#endif
