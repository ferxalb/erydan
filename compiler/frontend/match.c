/* `match` of 2027: the arms of a value that is an integer or an enum, each a
   list of constants. It becomes comparisons and branches joined as those of
   `if` are, so types, owners and initialization have no rules of its own. What
   it adds is that every value is covered exactly once. */
#include "frontend/parser.h"
enum {
  CASES = 256,    /* values that one `match` can name */
  ARM_VALUES = 64 /* and one `case` of it */
};
struct Match {
  Value value;
  unsigned variants; /* of an enum, and 0 for an integer */
  bool text;         /* the value is Text, lent for the whole of the match */
  Span spelled[CASES];
  unsigned n;
  uint64_t seen[CASES];
};
/* A constant of the type of the value, that no case before it has. */
static bool constant_case(Parser *p, Match *m, Value *out) {
  const Span at = p->tok;
  const unsigned before = p->ir->count;
  if (!expression(p, out, 0))
    return false;
  if (p->ir->count != before + 1 || p->ir->ins[before].op != CONSTANT ||
      out->reg != before)
    return fail(p, 250, at, "a case is a constant that no other case has");
  if (!is(p, out, m->value.type))
    return fail(p, 208, out->at, "type mismatch");
  const uint64_t v = p->ir->ins[before].value;
  for (unsigned k = 0; k < m->n; k++)
    if (m->seen[k] == v)
      return fail(p, 250, at, "a case is a constant that no other case has");
  if (m->n == CASES)
    return fail(p, 2, at, "case limit");
  m->seen[m->n++] = v;
  return true;
}
/* Whether two literals have the same bytes, however they are spelled. */
static bool same_literal(const Parser *p, Span a, Span b) {
  unsigned x = a.start + 1, y = b.start + 1, i = 0, j = 0, n = 0, m = 0;
  unsigned char s[4], t[4];
  for (;;) {
    if (i == n && x < a.end - 1)
      n = text_byte(p, &x, s), i = 0;
    if (j == m && y < b.end - 1)
      m = text_byte(p, &y, t), j = 0;
    if (i == n || j == m)
      return i == n && j == m;
    if (s[i++] != t[j++])
      return false;
  }
}
static bool text_case(Parser *p, Match *m, Value *out) {
  const Span at = p->tok;
  if (p->kind != TK_TEXT || has_holes(p, at))
    return fail(p, 250, at, "a case is a constant that no other case has");
  for (unsigned k = 0; k < m->n; k++)
    if (same_literal(p, m->spelled[k], at))
      return fail(p, 250, at, "a case is a constant that no other case has");
  if (m->n == CASES)
    return fail(p, 2, at, "case limit");
  m->spelled[m->n++] = at;
  return expression(p, out, 0);
}
/* From `case` on. The arm that names the last variants of an enum needs no
   comparison: a value of an enum is always one of its variants. */
bool arm(Parser *p, unsigned depth, Match *m) {
  const Span at = p->tok;
  if (depth > NEST)
    return fail(p, 2, at, "nesting limit");
  advance(p);
  Value values[ARM_VALUES];
  unsigned n = 0;
  do {
    if (n == ARM_VALUES)
      return fail(p, 2, p->tok, "case limit");
    if (!(m->text ? text_case(p, m, &values[n++])
                  : constant_case(p, m, &values[n++])))
      return false;
  } while (take(p, ','));
  if (m->variants && m->n == m->variants) {
    if (!block(p, depth + 1))
      return false;
    return p->kind == TK_END || fail(p, 212, p->tok, "unreachable code");
  }
  uint32_t also[ARM_VALUES];
  for (unsigned k = 0; k < n; k++) {
    Value left = m->value;
    if (!(m->text ? same_bytes(p, EQ, values[k].at, &left, &values[k])
                  : combine(p, EQ, values[k].at, &left, &values[k])))
      return false;
    const unsigned head = p->block;
    close_block(p, BRANCH, left.reg, at);
    if (k + 1 == n)
      return branches(p, depth, at, head, also, k, m);
    also[k] = head;
    if (!open_block(p, at))
      return false;
    p->ir->blocks[head].other = p->block;
  }
  return false; /* a case has at least one value */
}
bool matching(Parser *p, unsigned depth) {
  Match m = {0};
  advance(p);
  p->lends = true;
  if (!expression(p, &m.value, 0))
    return false;
  const unsigned t = decided(&p->types, m.value.type);
  const unsigned held = p->nheld;
  if (m.value.text) {
    /* Text that nobody has a name for would have to be released by every
       arm. */
    if (m.value.owner && !m.value.implied)
      return fail(p, 208, m.value.at, "type mismatch");
    if (!lend(p, &m.value))
      return false;
    hold(p, &m.value);
    m.text = true;
  } else if (t && is_enum(p->ir, t))
    m.variants = p->ir->types[t - TYPE_FIRST].count;
  else if (m.value.implied || m.value.owner || !within(p, &m.value, INTEGER))
    return fail(p, 208, m.value.at, "type mismatch");
  if (!ended(p))
    return false;
  while (take(p, TK_LINE))
    ;
  if (p->kind != TK_CASE)
    return fail(p, 102, p->tok, "expected case");
  const bool read = arm(p, depth, &m);
  p->nheld = held;
  return read;
}
