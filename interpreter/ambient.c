/* The interpreter's way to random bytes, the time of day and the settings that a
   caller permits (ADR 039). Names are checked here, before any host sees them,
   and what a host answers is checked like other input. */
#include "machine.h"
static uint64_t outcome(AccessOutcome what, uint64_t count) {
  return (uint64_t)what << OUTCOME_SHIFT | count;
}
/* What is offered is paid for before the host is asked. */
static bool pay(Machine *m, uint64_t n, Span at) {
  return spend(m, n / 8 + (n % 8 != 0), at);
}
bool is_setting(const unsigned char *name, size_t n) {
  static const char own[] = "ERYDAN_";
  if (!n || n > SETTING_NAME_BYTES)
    return false;
  for (size_t k = 0; k < n; k++) {
    const unsigned char c = name[k];
    if (c != '_' && !(c >= 'A' && c <= 'Z') && !(k && c >= '0' && c <= '9'))
      return false;
  }
  return n < sizeof own - 1 || memcmp(name, own, sizeof own - 1);
}
bool ambient_permitted(const Program *p, const Ambient *a, Error *e) {
  if (!(a && a->fill) && uses_effect(p, EFFECT_ENTROPY))
    *e = (Error){30, {0, 0}, "program needs permission for random bytes", 0};
  else if (!(a && a->now) && uses_effect(p, EFFECT_WALL_CLOCK))
    *e = (Error){31, {0, 0}, "program needs permission for the time of day", 0};
  else if (!(a && a->setting) && uses_effect(p, EFFECT_SETTING))
    *e = (Error){32, {0, 0}, "program needs permission for settings", 0};
  else
    return true;
  return false;
}
/* All of the bytes, or none: a part of them is never left for a secret. */
static uint64_t filled(const Ambient *a, const Ref *to) {
  const size_t n = (size_t)to->n;
  if (!n || a->fill(a->context, to->cells, n))
    return outcome(OUTCOME_OK, n);
  memset(to->cells, 0, n);
  return outcome(OUTCOME_FAILED, 0);
}
/* Whether a host may say this of a value and n bytes of room. */
static bool sound(const Moved *said, uint64_t n) {
  switch (said->outcome) {
  case OUTCOME_OK:
    return said->count <= n && said->count <= ARGUMENT_BYTES;
  case OUTCOME_SMALL:
    return said->count > n && said->count <= ARGUMENT_BYTES;
  case OUTCOME_MISSING:
  case OUTCOME_LARGE:
    return !said->count;
  default:
    return false;
  }
}
static uint64_t valued(const Ambient *a, const Ref *from, const Ref *to) {
  char name[SETTING_NAME_BYTES + 1];
  if (!is_setting(from->cells, (size_t)from->n))
    return outcome(OUTCOME_INVALID, 0);
  memcpy(name, from->cells, (size_t)from->n);
  name[from->n] = 0;
  const Moved said = a->setting(a->context, name, to->cells, (size_t)to->n);
  return sound(&said, to->n) ? outcome(said.outcome, said.count)
                             : outcome(OUTCOME_FAILED, 0);
}
bool host_ambient(Machine *m, const Inst *i, unsigned at) {
  const Ambient *a = m->run->grants->ambient;
  if (i->op == WALL_CLOCK) {
    m->v[at] = a->now(a->context);
    return true;
  }
  const Ref *first = &m->r[i->arg[0]];
  if (!pay(m, first->n, i->at))
    return false;
  if (i->op == ENTROPY) {
    m->v[at] = filled(a, first);
    return true;
  }
  const Ref *to = &m->r[i->arg[1]];
  if (!pay(m, to->n, i->at))
    return false;
  m->v[at] = valued(a, first, to);
  return true;
}
