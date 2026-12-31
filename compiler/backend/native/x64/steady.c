/* Constants that a loop asks for again and again and that no instruction can
   carry, in registers that no value needs there. Each would be ten bytes of
   code in every turn. Values come first: only what the allocator left over is
   used, so nothing goes to the frame for a constant. The registers are set by
   the one block that leads into the loop, and the claim says for each block of
   the loop that they still hold what they did. */
#include "backend/native/x64/build.h"
enum { LOOPS_MOST = 64, WANTED = 6, MACHINE_REGISTERS = 27 };
/* The constant that select.c needs in a register for an instruction, besides
   operands that it cannot carry. */
static bool wants(const Work *w, unsigned at, uint64_t *v) {
  const Inst *i = &w->p->ins[at];
  uint64_t c;
  Reciprocal by;
  bool next;
  if (i->type != U64 && !(is_integer(i->type) && !is_signed(i->type)))
    return false;
  if (i->n != 2 || w->role[value_of(w, at)] == ROLE_ALIAS ||
      divided_before(w, at))
    return false;
  unsigned lhs = i->arg[0], rhs = i->arg[1];
  const bool comm = i->op == ADD || i->op == MUL ||
                    (i->op >= BAND && i->op <= BXOR);
  if (comm && constant_value(w, lhs, &c) && !constant_value(w, rhs, &c)) {
    unsigned swap = lhs;
    lhs = rhs;
    rhs = swap;
  }
  if (constant_value(w, lhs, &c) || !constant_value(w, rhs, &c))
    return false;
  if (i->op == DIV || i->op == REM) {
    if (!multiplier_for(w, c, &by, &next))
      return false;
    *v = by.multiplier;
    return !encodes(*v);
  }
  if (i->op == MUL && i->type == U64 && !leaves(w, at, OMIT_FIRST) &&
      limits_product(c)) {
    *v = UINT64_MAX / c;
    return !encodes(*v);
  }
  *v = c;
  return (i->op == ADD || i->op == SUB || (i->op >= BAND && i->op <= BXOR)) &&
         !encodes(c);
}
/* The most wanted of the blocks from `first` to `last`, the earliest first
   among equals. */
static unsigned most_wanted(const Work *w, uint32_t first, uint32_t last,
                            uint64_t out[WANTED]) {
  enum { SEEN = 16 };
  uint64_t value[SEEN], v;
  unsigned count[SEEN], n = 0, chosen = 0;
  const Block *block = &w->p->blocks[w->f->block];
  for (uint32_t b = first; b <= last; b++)
    for (unsigned at = block[b].first; at < block[b].end; at++) {
      if (!wants(w, at, &v))
        continue;
      unsigned k = 0;
      while (k < n && value[k] != v)
        k++;
      if (k == SEEN)
        continue;
      if (k == n) {
        value[n] = v;
        count[n++] = 0;
      }
      count[k]++;
    }
  while (chosen < WANTED) {
    unsigned best = SEEN;
    for (unsigned k = 0; k < n; k++)
      if (count[k] && (best == SEEN || count[k] > count[best]))
        best = k;
    if (best == SEEN)
      break;
    out[chosen++] = value[best];
    count[best] = 0;
  }
  return chosen;
}
static uint32_t position(const Work *w, unsigned instruction) {
  return 2 * (instruction - w->f->first) + 1;
}
uint32_t x64_spare(const Work *w, const Registers *r, const Loop *loop) {
  const Block *block = &w->p->blocks[w->f->block];
  const uint32_t from = position(w, block[loop->before].end),
                 to = position(w, block[loop->last].end);
  bool busy[MACHINE_REGISTERS] = {false};
  for (uint32_t v = 0; v < w->values; v++)
    if (w->role[v] == ROLE_PLACE && w->place[v] >= PLACE_REG &&
        w->place[v] < PLACE_FRAME && w->from[v] <= to && w->to[v] >= from)
      busy[w->place[v] - PLACE_REG] = true;
  /* No two of these loops share a block, but one may be the way into the
     next. */
  for (uint32_t k = 0; k < w->nsteady; k++)
    if (w->steady[k].last >= loop->before)
      busy[w->steady[k].reg] = true;
  for (uint32_t k = 0; k < w->nlasting; k++)
    if (w->lasting[k].last >= loop->before)
      busy[w->lasting[k].reg] = true;
  const bool calls = w->calls[block[loop->last].end - w->f->first] !=
                     w->calls[block[loop->first].first - w->f->first];
  for (unsigned k = calls ? r->nscratch : 0; k < r->nscratch + r->nkept; k++) {
    unsigned reg = k < r->nscratch ? r->scratch[k] : r->kept[k - r->nscratch];
    if (!busy[reg])
      return reg;
  }
  return NOWHERE;
}
/* Puts them where nothing lives from the end of the block before the loop to
   the end of the loop. */
static void settle(Work *w, const Registers *r, const Loop *loop) {
  uint64_t value[WANTED];
  const unsigned n = most_wanted(w, loop->first, loop->last, value);
  for (unsigned k = 0; k < n && w->nsteady < STEADY; k++) {
    const uint32_t reg = x64_spare(w, r, loop);
    if (reg == NOWHERE)
      return;
    w->steady[w->nsteady++] = (Steady){.first = loop->first,
                                       .last = loop->last,
                                       .before = loop->before,
                                       .reg = reg,
                                       .value = value[k]};
  }
}
void x64_steady(Work *w, const Registers *r) {
  const Block *block = &w->p->blocks[w->f->block];
  const uint32_t base = w->f->block;
  w->nsteady = w->nlasting = w->nwide = 0;
  if (w->every_check)
    return;
  /* The ways back, by where they end, for the innermost loops only: the last
     one that was closed must not lie within this one. */
  uint32_t done = 0; /* no block below this one is looked at again */
  unsigned loops = 0;
  for (uint32_t b = 0; b < w->blocks && loops < LOOPS_MOST; b++) {
    uint32_t to[2] = {block[b].to - base, block[b].other - base};
    unsigned n = block[b].term == JUMP ? 1 : block[b].term == BRANCH ? 2 : 0;
    uint32_t head = NOWHERE;
    for (unsigned k = 0; k < n; k++)
      if (to[k] <= b && (head == NOWHERE || to[k] < head))
        head = to[k];
    if (head == NOWHERE)
      continue;
    const bool inner = head >= done && head;
    done = b + 1;
    if (!inner)
      continue;
    loops++;
    /* The loop is entered at its head, from one block before it, and all that
       leads into it from elsewhere is that. */
    uint32_t before = NOWHERE;
    bool simple = true;
    for (uint32_t j = 0; j < w->blocks && simple; j++) {
      const bool within = j >= head && j <= b;
      const unsigned ways = block[j].term == JUMP     ? 1
                            : block[j].term == BRANCH ? 2
                                                      : 0;
      for (unsigned k = 0; k < ways && !within; k++) {
        const uint32_t there = (k ? block[j].other : block[j].to) - base;
        if (there < head || there > b)
          continue;
        simple =
            there == head && j < head && (before == NOWHERE || before == j);
        before = j;
        if (!simple)
          break;
      }
    }
    if (simple && before != NOWHERE) {
      const Loop loop = {before, head, b};
      if (w->x64) {
        x64_last(w, r, &loop);
        x64_widen(w, &loop);
      }
      settle(w, r, &loop);
    }
  }
}
