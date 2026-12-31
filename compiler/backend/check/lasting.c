/* Elements that registers hold from block to block, by which a loop has what
   the turn before it wrote or read. The claim says which, and an induction shows
   it: every way into such a block has the element in the register, and what is
   there on entry is a new name for it. The name stays true for as long as
   facts.c remembers the element, which a write that could reach it ends.

   The first turn needs a read that the program has not. It changes nothing, and
   it is let through only of storage that exists and below its length, so it
   cannot fail either. */
#include "backend/check/witness.h"
#define FAR (INT64_C(1) << 60)
/* Whether a value is the address of storage with elements of this type. The
   length of storage is the value after it. */
static bool storage_of(const Witness *w, uint32_t v, unsigned type) {
  for (unsigned r = w->f->first; r < w->f->end; r++)
    if (value_at(w, r) == v)
      return reference(w->p->ins[r].type) && w->p->ins[r].elem == type &&
             is_primitive(type);
  return false;
}
bool claimed_lasting(Witness *w) {
  const Claim *c = w->c;
  for (uint32_t k = 0; k < c->nlasting; k++) {
    const Lasting *l = &c->lasting[k];
    if (!l->first || l->first > l->last || l->last >= c->blocks)
      return refuse(w, "an element is claimed of no block");
    if (!storage_of(w, l->base, l->type) || l->index >= c->values ||
        l->past > FAR || l->past < -FAR)
      return refuse(w, "an element is claimed of what is no storage");
  }
  return true;
}
static bool lasts(const Lasting *l, uint32_t block) {
  return block >= l->first && block <= l->last;
}
bool lasting_learns(const Witness *w, uint32_t block) {
  const Block *b = &w->p->blocks[w->f->block + block];
  const uint32_t to = b->to - w->f->block, other = b->other - w->f->block;
  for (uint32_t k = 0; k < w->c->nlasting; k++) {
    const Lasting *l = &w->c->lasting[k];
    if (l->before == block || (b->term != RETURN && lasts(l, to)) ||
        (b->term == BRANCH && lasts(l, other)))
      return true;
  }
  return false;
}
/* Where the element lies, or 0 if the storage or the index is not known. */
static Term place(Witness *w, const Lasting *l) {
  Term base = claimed(w, l->base), index = claimed(w, l->index);
  if (!base || !index)
    return 0;
  const unsigned bytes = type_bytes(l->type);
  return t_at(&w->terms, base, index, bytes, (uint64_t)l->past * bytes);
}
bool lasting_there(Witness *w, uint32_t block) {
  for (uint32_t k = 0; k < w->c->nlasting; k++) {
    const Lasting *l = &w->c->lasting[k];
    if (!lasts(l, block))
      continue;
    const Term where = place(w, l), x = usable(w, l->reg) ? w->reg[l->reg] : 0;
    if (!where || !x || known_element(w, where, l->type) != x)
      return refuse(w, "an element is not where the next block expects it");
  }
  return true;
}
bool lasting_here(Witness *w, uint32_t block) {
  for (uint32_t k = 0; k < w->c->nlasting; k++) {
    const Lasting *l = &w->c->lasting[k];
    if (!lasts(l, block))
      continue;
    const Term where = place(w, l);
    if (!where || !usable(w, l->reg) || w->reg[l->reg])
      return refuse(w, "a claim puts an element where something else is");
    const Term x = t_name(&w->terms, NAME_LASTING, k);
    w->reg[l->reg] = x;
    remember_element(w, where, l->type, x, false);
    learn_range(w, x, l->type);
  }
  return true;
}
/* index + past is an index of the storage as a whole number, not only modulo
   2^64. */
static bool inside(Witness *w, const Lasting *l) {
  const Term zero = t_constant(&w->terms, 0), index = claimed(w, l->index),
             length = claimed(w, l->base + 1);
  return index && length && shown(w, zero, -l->past, index) &&
         shown(w, index, l->past + 1, length);
}
bool lasting_read(Witness *w, uint32_t block) {
  for (uint32_t k = 0; k < w->c->nlasting; k++) {
    const Lasting *l = &w->c->lasting[k];
    if (l->before != block)
      continue;
    const Term where = place(w, l);
    if (!where || !inside(w, l))
      return refuse(w, "an element is read early that may not exist");
    const Event e = next_event(w);
    if (e.kind != E_READ || e.where != where ||
        e.bytes != type_bytes(l->type) ||
        (e.bytes < 8 && e.sign != is_signed(l->type)))
      return refuse(w, "an element is not read early as it is claimed");
    Term x = known_element(w, where, l->type);
    if (!x)
      x = t_name(&w->terms, NAME_LASTING, w->c->nlasting + k);
    w->reg[e.into] = x;
    remember_element(w, where, l->type, x, false);
  }
  return true;
}
