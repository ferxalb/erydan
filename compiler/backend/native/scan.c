/* Which register each value gets: linear scan over the intervals that live.c
   found, in the order that allocate.c gives. When registers run out, the value
   that is touched least for the time it lives goes to the frame. The scan looks
   at most at every register for each value, and nothing depends on addresses or
   on the host. This is the scan in C: the one that `stage` has, and what
   scan_part.c is held against. */
#include "backend/native/native.h"
typedef struct {
  Work *w;
  const Registers *r;
  uint32_t holds[MACHINE]; /* the value in each register, or NOWHERE */
} Scan;
static bool across_call(const Work *w, uint32_t v) {
  /* A call between the two positions, neither read by it last nor written by
     it first. */
  uint32_t low = w->from[v] / 2 - (w->from[v] % 2 == 0),
           high = (w->to[v] - 1) / 2;
  return high > low && w->calls[high] != w->calls[low];
}
static bool listed(const unsigned char *list, unsigned n, unsigned reg) {
  for (unsigned k = 0; k < n; k++)
    if (list[k] == reg)
      return true;
  return false;
}
static bool vacant(const Scan *s, unsigned reg, bool across) {
  return s->holds[reg] == NOWHERE &&
         (listed(s->r->kept, s->r->nkept, reg) ||
          (!across && listed(s->r->scratch, s->r->nscratch, reg)));
}
static void take(Scan *s, uint32_t v, unsigned reg) {
  s->holds[reg] = v;
  s->w->place[v] = PLACE_REG + reg;
}
static void place(Scan *s, uint32_t v) {
  Work *w = s->w;
  const Registers *r = s->r;
  bool across = across_call(w, v);
  if (w->near[v]) {
    uint32_t p = located(w, w->near[v] - 1);
    if (p >= PLACE_REG && p < PLACE_FRAME && vacant(s, p - PLACE_REG, across)) {
      take(s, v, p - PLACE_REG);
      return;
    }
  }
  if (w->hint[v] && vacant(s, w->hint[v] - 1, across)) {
    take(s, v, w->hint[v] - 1);
    return;
  }
  for (unsigned k = 0; !across && k < r->nscratch; k++)
    if (s->holds[r->scratch[k]] == NOWHERE) {
      take(s, v, r->scratch[k]);
      return;
    }
  for (unsigned k = 0; k < r->nkept; k++)
    if (s->holds[r->kept[k]] == NOWHERE) {
      take(s, v, r->kept[k]);
      return;
    }
  /* The cheapest to keep in the frame, this one included: the one touched least
     for the time it holds a register. A value that is only touched often
     because it lives long would otherwise keep out many short ones. */
  uint32_t least = v;
  unsigned from = MACHINE;
  for (unsigned reg = 0; reg < MACHINE; reg++) {
    uint32_t u = s->holds[reg];
    if (u == NOWHERE || (across && !listed(r->kept, r->nkept, reg)))
      continue;
    uint64_t a = w->to[u] - w->from[u] + UINT64_C(1),
             b = w->to[least] - w->from[least] + UINT64_C(1);
    if (w->weight[u] * b < w->weight[least] * a) {
      least = u;
      from = reg;
    }
  }
  w->place[least] = PLACE_FRAME;
  if (least != v)
    take(s, v, from);
}
bool scan(Work *w, const Registers *r) {
  Scan s = {.w = w, .r = r};
  for (unsigned reg = 0; reg < MACHINE; reg++)
    s.holds[reg] = NOWHERE;
  const uint32_t last = 2 * w->instructions + 2;
  for (uint32_t at = 0; at <= last; at++) {
    if (w->head[at] == NOWHERE)
      continue;
    for (unsigned reg = 0; reg < MACHINE; reg++)
      if (s.holds[reg] != NOWHERE && w->to[s.holds[reg]] < at)
        s.holds[reg] = NOWHERE;
    for (uint32_t v = w->head[at]; v != NOWHERE; v = w->next[v])
      place(&s, v);
  }
  return true;
}
