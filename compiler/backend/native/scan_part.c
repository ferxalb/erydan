/* The scan of scan.c in Erydan: tooling/erydan/registers.ery. `stage` makes
   it with scan.c, and nothing chooses between them while it runs. Here each
   value that needs a place becomes a row, in the order in which they start.
   Which register it gets, and which value goes to the frame, is decided there.
 */
#include "backend/native/native.h"
#ifdef ERYDAN_NATIVE_PARTS
#include "registers_part.h"
#include "part.h"
#define ASK(result, name, ...) ran(ery_##name(__VA_ARGS__, &(result)))
#else
#include "registers_part.c"
#define ASK(result, name, ...) (result) = erydan_##name(__VA_ARGS__)
#endif
enum { ROW = 6, ROWS = 256, HELD = 4 * MACHINE };
typedef struct {
  Work *w;
  unsigned char lent[2 + 2 * MACHINE]; /* how many of each, then the numbers */
  size_t nlent;
  uint32_t rows[ROW * ROWS], n;
  uint32_t holds[HELD]; /* by register: the value + 1, its interval, weight */
} Rows;
static bool hand_over(Rows *s) {
  const Work *w = s->w;
  uint64_t done = 0;
  ASK(done, registers_scan, s->lent, s->nlent, s->rows, s->n, w->calls,
      (size_t)w->instructions + 1, s->holds, HELD, w->place, w->values);
  const bool all = done == s->n;
  s->n = 0;
  return all;
}
/* The value whose place a value would like, + 1, or 0 if that has none. */
static uint32_t wanted(const Work *w, uint32_t near) {
  if (!near)
    return 0;
  uint32_t v = near - 1;
  if (w->role[v] == ROLE_SHARED || w->role[v] == ROLE_ALIAS)
    v = w->same[v];
  return w->role[v] == ROLE_PLACE ? v + 1 : 0;
}
bool scan(Work *w, const Registers *r) {
  Rows s = {.w = w, .nlent = 2};
  if (r->nscratch > MACHINE || r->nkept > MACHINE)
    return false;
  s.lent[0] = (unsigned char)r->nscratch;
  s.lent[1] = (unsigned char)r->nkept;
  for (unsigned k = 0; k < r->nscratch; k++)
    s.lent[s.nlent++] = r->scratch[k];
  for (unsigned k = 0; k < r->nkept; k++)
    s.lent[s.nlent++] = r->kept[k];
  const uint32_t last = 2 * w->instructions + 2;
  for (uint32_t at = 0; at <= last; at++)
    for (uint32_t v = w->head[at]; v != NOWHERE; v = w->next[v]) {
      uint32_t *row = &s.rows[s.n];
      row[0] = v;
      row[1] = w->from[v];
      row[2] = w->to[v];
      row[3] = w->weight[v];
      row[4] = wanted(w, w->near[v]);
      row[5] = w->hint[v];
      s.n += ROW;
      if (s.n == ROW * ROWS && !hand_over(&s))
        return false;
    }
  return !s.n || hand_over(&s);
}
