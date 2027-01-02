/* The interpreter's deterministic boundary for snapshot store publication
   (ADR 038, EryIR 15). Proposed snapshot metadata is checked before calling
   the host, and host answers are validated like hostile input. */
#include "machine.h"
static uint64_t store_result(StoreOutcome what, uint64_t count) {
  return (uint64_t)what << OUTCOME_SHIFT | count;
}
static bool pay(Machine *m, uint64_t n, Span at) {
  return spend(m, n / 8 + (n % 8 != 0), at);
}
static uint64_t word_le(const unsigned char *bytes, uint64_t at) {
  uint64_t value = 0;
  for (unsigned k = 0; k < 8; k++)
    value |= (uint64_t)bytes[at + k] << (k * 8);
  return value;
}
static bool header_ok(const unsigned char *bytes, uint64_t n, uint64_t *gen) {
  if (n < 32 || word_le(bytes, 0) != UINT64_C(0x00023150414e5345))
    return false;
  const uint64_t slots = word_le(bytes, 8), room = word_le(bytes, 16),
                 generation = word_le(bytes, 24), payload = n - 32;
  if (!slots || !room || !generation || payload < 16 || room > payload - 16)
    return false;
  const uint64_t stride = 16 + room;
  if (payload / stride != slots || payload % stride != 0)
    return false;
  *gen = generation;
  return true;
}
static bool sound(const StoreMoved *said, bool commits, uint64_t n) {
  switch (said->outcome) {
  case STORE_OK:
    return commits ? said->count == n : said->count <= n;
  case STORE_SMALL:
    return !commits && said->count == n;
  case STORE_MISSING:
    return !commits && !said->count;
  case STORE_BUSY:
  case STORE_CONFLICT:
  case STORE_UNKNOWN_COMMIT:
    return commits && !said->count;
  case STORE_INVALID:
  case STORE_FAILED:
    return !said->count;
  default:
    return false;
  }
}
bool host_store(Machine *m, const Inst *i, unsigned at) {
  const Store *store = m->run->grants->store;
  if (i->op == STORE_READ) {
    const Ref *buf = &m->r[i->arg[0]];
    if (!pay(m, buf->n, i->at))
      return false;
    const StoreMoved said =
        store->read(store->context, buf->cells, (size_t)buf->n);
    m->v[at] = sound(&said, false, buf->n)
                   ? store_result(said.outcome, said.count)
                   : store_result(STORE_FAILED, 0);
    return true;
  }
  const uint64_t expected = m->v[i->arg[0]];
  const Ref *data = &m->r[i->arg[1]];
  if (!pay(m, data->n, i->at))
    return false;
  uint64_t generation = 0;
  if (expected == UINT64_MAX || !header_ok(data->cells, data->n, &generation) ||
      generation != expected + 1) {
    m->v[at] = store_result(STORE_INVALID, 0);
    return true;
  }
  const StoreMoved said =
      store->commit(store->context, expected, data->cells, (size_t)data->n);
  m->v[at] = sound(&said, true, data->n)
                 ? store_result(said.outcome, said.count)
                 : store_result(STORE_FAILED, 0);
  return true;
}
