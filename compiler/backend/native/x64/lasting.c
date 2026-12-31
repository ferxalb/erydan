/* The element that a turn of a loop wrote or read and that the next one reads,
   in a register that is left over. The loop then waits for no memory between
   one turn and the next. Its first turn finds the element read by the block
   before the loop, which may only read what is certain to exist: so the storage
   is an array of the frame, whose length is known, and the counter starts at a
   constant.

   The loop has a head without storage and one block behind it, which adds a
   constant to the counter once. Nothing else in it may write to where the
   element lies or make the witness forget it. */
#include "backend/native/x64/build.h"
/* The counter of a loop: its slot, the store that changes it, and by how much
   each turn. */
typedef struct {
  uint64_t slot; /* as an instruction names it */
  unsigned store;
  uint64_t step;
} Counter;
/* Whether a register of a block is the counter as the block found it and `add`
   more, modulo 2^64. */
static bool counts(const Work *w, const Block *b, const Counter *c,
                   unsigned reg, uint64_t *add) {
  enum { DEPTH = 4 };
  *add = 0;
  for (unsigned n = 0; n < DEPTH && reg >= b->first && reg < b->end; n++) {
    const Inst *i = &w->p->ins[reg];
    uint64_t by;
    if (i->type != U64)
      return false;
    if (i->op == LOAD) {
      *add += reg > c->store ? c->step : 0;
      return i->target == c->slot;
    }
    if ((i->op != ADD && i->op != SUB && i->op != WADD && i->op != WSUB) ||
        !constant_value(w, i->arg[1], &by))
      return false;
    *add += i->op == ADD || i->op == WADD ? by : 0 - by;
    reg = i->arg[0];
  }
  return false;
}
/* The counter that a slot is, if the block stores to it once. */
static bool counter_of(const Work *w, const Block *b, uint64_t slot,
                       Counter *c) {
  *c = (Counter){.slot = slot, .store = b->end};
  for (unsigned at = b->first; at < b->end; at++) {
    const Inst *i = &w->p->ins[at];
    if (i->op != STORE || i->target != slot)
      continue;
    if (c->store != b->end)
      return false;
    c->store = at;
  }
  return c->store != b->end &&
         counts(w, b, c, w->p->ins[c->store].arg[0], &c->step) && c->step;
}
/* Whether nothing in a block could change an element of an array or hide it
   from the witness, but for one write that is given. */
static bool quiet(const Work *w, const Block *b, unsigned array,
                  unsigned source) {
  for (unsigned at = b->first; at < b->end; at++) {
    const Inst *i = &w->p->ins[at];
    if (i->op == SET
            ? at != source && (i->arg[0] == array ||
                               !frame_array(&w->p->ins[i->arg[0]]))
            : !plain(i->op) && i->op != LOAD && i->op != STORE &&
                  i->op != LEN && i->op != INDEX)
      return false;
  }
  return true;
}
/* The last value that a block leaves in a slot, if that is a constant. */
static bool starts_at(const Work *w, const Block *b, uint64_t slot,
                      uint64_t *v) {
  for (unsigned at = b->end; at-- > b->first;) {
    const Inst *i = &w->p->ins[at];
    if (i->op == STORE && i->target == slot)
      return constant_value(w, i->arg[0], v);
  }
  return false;
}
/* What brings the element of the next turn: a write if there is one to the
   array, or else a read, whose value has a place. */
static unsigned source_for(const Work *w, const Block *b, const Counter *c,
                           unsigned reader, uint64_t past) {
  const unsigned array = w->p->ins[reader].arg[0];
  unsigned found = reader;
  for (unsigned at = reader + 1; at < b->end; at++) {
    const Inst *i = &w->p->ins[at];
    uint64_t add;
    if ((i->op != INDEX && i->op != SET) || i->arg[0] != array ||
        !counts(w, b, c, i->arg[1], &add) || add != past + c->step)
      continue;
    if (i->op == SET)
      return at;
    if (w->role[value_of(w, at)] == ROLE_PLACE && !leaves(w, at, OMIT_ACCESS))
      found = at;
  }
  return found;
}
static void keep(Work *w, const Registers *r, const Loop *loop,
                 unsigned reader) {
  const Block *block = &w->p->blocks[w->f->block], *b = &block[loop->last];
  const Inst *i = &w->p->ins[reader];
  const unsigned array = i->arg[0];
  Counter c;
  uint64_t past, start;
  if (i->op != INDEX || !frame_array(&w->p->ins[array]) ||
      w->role[value_of(w, reader)] != ROLE_PLACE ||
      leaves(w, reader, OMIT_ACCESS) || w->nlasting == LASTING)
    return;
  /* The slot that its index comes from. */
  unsigned from = i->arg[1];
  while (from >= b->first && from < b->end && w->p->ins[from].op != LOAD &&
         w->p->ins[from].n)
    from = w->p->ins[from].arg[0];
  if (from < b->first || from >= b->end || w->p->ins[from].op != LOAD ||
      !counter_of(w, b, w->p->ins[from].target, &c) ||
      !counts(w, b, &c, i->arg[1], &past) ||
      !starts_at(w, &block[loop->before], c.slot, &start) ||
      start + past >= w->extent[array - w->f->first] ||
      (past > INT32_MAX && past < UINT64_MAX - INT32_MAX))
    return;
  /* The witness gives an element one name, so it lies in one register. A second
     read of it stays one. */
  const uint32_t base = value_of(w, array),
                 index = w->slot_base[c.slot - w->f->slot];
  for (uint32_t k = 0; k < w->nlasting; k++)
    if (w->lasting[k].first == loop->first && w->lasting[k].base == base &&
        w->lasting[k].index == index && w->lasting[k].past == (int64_t)past)
      return;
  const unsigned source = source_for(w, b, &c, reader, past);
  if (source == reader || !quiet(w, &block[loop->first], array, source) ||
      !quiet(w, b, array, source))
    return;
  const uint32_t reg = x64_spare(w, r, loop);
  if (reg == NOWHERE)
    return;
  const uint32_t n = w->nlasting++;
  w->lasting[n] = (Lasting){.first = loop->first,
                            .last = loop->last,
                            .before = loop->before,
                            .reg = reg,
                            .base = base,
                            .index = index,
                            .past = (int64_t)past,
                            .type = (unsigned char)i->type};
  w->turning[n] = (Turning){reader, source, (uint32_t)(start + past)};
  w->omit[reader - w->f->first] |= OMIT_ACCESS;
  w->leaves_out = true;
}
void x64_last(Work *w, const Registers *r, const Loop *loop) {
  const Block *block = &w->p->blocks[w->f->block], *b = &block[loop->last];
  if (loop->last != loop->first + 1 || b->term != JUMP ||
      block[loop->first].term != BRANCH || block[loop->before].term != JUMP ||
      block[loop->first].to - w->f->block != loop->last)
    return;
  for (unsigned at = block[loop->first].first; at < block[loop->first].end; at++)
    if (w->p->ins[at].op == STORE)
      return;
  for (unsigned at = b->first; at < b->end; at++)
    keep(w, r, loop, at);
}
/* The register that has the element of a read, or NOWHERE. */
uint32_t x64_lasting_for(const Work *w, unsigned at) {
  for (uint32_t k = 0; k < w->nlasting; k++)
    if (w->turning[k].reader == at)
      return w->lasting[k].reg;
  return NOWHERE;
}
void x64_next_element(Selection *s, unsigned at) {
  const Work *w = s->w;
  for (uint32_t k = 0; k < w->nlasting; k++)
    if (w->turning[k].source == at) {
      const Inst *i = &w->p->ins[at];
      two(s, M_MOV, reg(w->lasting[k].reg),
          i->op == SET ? value(s, i->arg[2]) : result(s, at));
    }
}
void x64_first_element(Selection *s) {
  const Work *w = s->w;
  for (uint32_t k = 0; k < w->nlasting; k++) {
    const Lasting *l = &w->lasting[k];
    if (l->before != s->block)
      continue;
    const Operand area = at_place(s, located(w, l->base)),
                  from = stack(area.offset + w->turning[k].start *
                                                 type_bytes(l->type));
    if (type_bytes(l->type) == 8)
      two(s, M_MOV, reg(l->reg), from);
    else
      extend(s, reg(l->reg), from, l->type);
  }
}
