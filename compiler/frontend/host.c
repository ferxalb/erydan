/* The operations of the host that only the standard library names: streams,
   arguments, files, sockets, the store, the ambient effects and the bulk
   operations on bytes. Each has its own operands, and what it writes makes the
   parameter exclusive. */
#include "frontend/parser.h"
/* A transfer between a standard stream and a parameter that is a slice of u8.
   Reading writes to its elements, as any store does. */
static bool host_operation(Parser *p, unsigned op, Span at, Value *out,
                           unsigned depth) {
  Value bytes;
  if (!expression(p, &bytes, depth + 1) || !need(p, ')'))
    return false;
  if (!require(p, &bytes, VIEW, bytes.at) || !unify(&p->types, bytes.elem, U8))
    return fail(p, 208, bytes.at, "type mismatch");
  if (op == READ_IN)
    written(p, bytes.root);
  Inst i = {.op = (unsigned char)op, .type = U64, .at = at, .n = 1};
  i.arg[0] = bytes.reg;
  return emit(p, i, out);
}
/* The operations on arguments, files, sockets, clocks, random bytes and
   settings: nothing, one slice of bytes, or a number or bytes and then bytes
   that are read or written. */
static bool access_operation(Parser *p, unsigned op, Span at, Value *out,
                             unsigned depth) {
  const bool number = op == ARG_GET || (op >= NET_LISTEN && op <= NET_WRITABLE),
             writes = op != CREATE_FILE && op != NET_READABLE &&
                      op != NET_WRITABLE && op != NET_SEND,
             alone = op == NET_CLOSE || op == ENTROPY;
  Inst i = {.op = (unsigned char)op, .type = U64, .at = at};
  if (op == ARG_COUNT || op == CLOCK || op == WALL_CLOCK)
    return need(p, ')') && emit(p, i, out);
  Value first, bytes;
  if (!expression(p, &first, depth + 1) ||
      !require(p, &first, number ? U64 : VIEW, first.at))
    return false;
  if (alone)
    bytes = first;
  else if (!need(p, ',') || !expression(p, &bytes, depth + 1) ||
           !require(p, &bytes, VIEW, bytes.at))
    return false;
  if (!need(p, ')'))
    return false;
  if ((!number && !unify(&p->types, first.elem, U8)) ||
      !unify(&p->types, bytes.elem, U8))
    return fail(p, 208, bytes.at, "type mismatch");
  if (writes)
    written(p, bytes.root);
  i.n = alone ? 1 : 2;
  i.arg[0] = first.reg;
  i.arg[1] = alone ? 0 : bytes.reg;
  return emit(p, i, out);
}
/* Bounded snapshot store publication primitives (std::store, EryIR 15). */
static bool store_operation(Parser *p, unsigned op, Span at, Value *out,
                            unsigned depth) {
  Inst i = {.op = (unsigned char)op, .type = U64, .at = at};
  if (op == STORE_READ) {
    Value bytes;
    if (!expression(p, &bytes, depth + 1) || !need(p, ')'))
      return false;
    if (!require(p, &bytes, VIEW, bytes.at) || !unify(&p->types, bytes.elem, U8))
      return fail(p, 208, bytes.at, "type mismatch");
    written(p, bytes.root);
    i.n = 1;
    i.arg[0] = bytes.reg;
    return emit(p, i, out);
  }
  Value expected, bytes;
  if (!expression(p, &expected, depth + 1) ||
      !require(p, &expected, U64, expected.at) || !need(p, ',') ||
      !expression(p, &bytes, depth + 1) || !need(p, ')'))
    return false;
  if (!require(p, &bytes, VIEW, bytes.at) || !unify(&p->types, bytes.elem, U8))
    return fail(p, 208, bytes.at, "type mismatch");
  i.n = 2;
  i.arg[0] = expected.reg;
  i.arg[1] = bytes.reg;
  return emit(p, i, out);
}
/* Scalable network/DNS/TLS primitives (std::netx, EryIR 13). */
static bool netx_operation(Parser *p, unsigned op, Span at, Value *out,
                           unsigned depth) {
  Inst i = {.op = (unsigned char)op, .type = U64, .at = at};
  Value a, b, c;
  switch (op) {
  case NETX_BIND:
  case NETX_CONNECT:
    if (!expression(p, &a, depth + 1) || !require(p, &a, VIEW, a.at) ||
        !need(p, ',') || !expression(p, &b, depth + 1) ||
        !require(p, &b, U64, b.at) || !need(p, ',') ||
        !expression(p, &c, depth + 1) || !require(p, &c, U64, c.at) ||
        !need(p, ')'))
      return false;
    if (!unify(&p->types, a.elem, U8))
      return fail(p, 208, a.at, "type mismatch");
    i.n = 3;
    i.arg[0] = a.reg;
    i.arg[1] = b.reg;
    i.arg[2] = c.reg;
    return emit(p, i, out);
  case NETX_ACCEPT:
    if (!expression(p, &a, depth + 1) || !require(p, &a, U64, a.at) ||
        !need(p, ',') || !expression(p, &b, depth + 1) ||
        !require(p, &b, U64, b.at) || !need(p, ')'))
      return false;
    i.n = 2;
    i.arg[0] = a.reg;
    i.arg[1] = b.reg;
    return emit(p, i, out);
  case NETX_RECV:
  case NETX_WAIT:
  case NETX_SEND:
    if (!expression(p, &a, depth + 1) || !require(p, &a, U64, a.at) ||
        !need(p, ',') || !expression(p, &b, depth + 1) ||
        !require(p, &b, VIEW, b.at) || !need(p, ')'))
      return false;
    if (!unify(&p->types, b.elem, U8))
      return fail(p, 208, b.at, "type mismatch");
    if (op != NETX_SEND)
      written(p, b.root);
    i.n = 2;
    i.arg[0] = a.reg;
    i.arg[1] = b.reg;
    return emit(p, i, out);
  case NETX_CTL:
    if (!expression(p, &a, depth + 1) || !require(p, &a, U64, a.at) ||
        !need(p, ',') || !expression(p, &b, depth + 1) ||
        !require(p, &b, U64, b.at) || !need(p, ',') ||
        !expression(p, &c, depth + 1) || !require(p, &c, U64, c.at) ||
        !need(p, ')'))
      return false;
    i.n = 3;
    i.arg[0] = a.reg;
    i.arg[1] = b.reg;
    i.arg[2] = c.reg;
    return emit(p, i, out);
  case NETX_TLS_CONFIG:
    if (!expression(p, &a, depth + 1) || !require(p, &a, U64, a.at) ||
        !need(p, ',') || !expression(p, &b, depth + 1) ||
        !require(p, &b, VIEW, b.at) || !need(p, ',') ||
        !expression(p, &c, depth + 1) || !require(p, &c, VIEW, c.at) ||
        !need(p, ')'))
      return false;
    if (!unify(&p->types, b.elem, U8) || !unify(&p->types, c.elem, U8))
      return fail(p, 208, at, "type mismatch");
    i.n = 3;
    i.arg[0] = a.reg;
    i.arg[1] = b.reg;
    i.arg[2] = c.reg;
    return emit(p, i, out);
  default: /* NETX_RESOLVE */
    if (!expression(p, &a, depth + 1) || !require(p, &a, VIEW, a.at) ||
        !need(p, ',') || !expression(p, &b, depth + 1) ||
        !require(p, &b, VIEW, b.at) || !need(p, ')'))
      return false;
    if (!unify(&p->types, a.elem, U8) || !unify(&p->types, b.elem, U8))
      return fail(p, 208, at, "type mismatch");
    written(p, b.root);
    i.n = 2;
    i.arg[0] = a.reg;
    i.arg[1] = b.reg;
    return emit(p, i, out);
  }
}
/* A copy of all bytes of one parameter into another one, if they fit there. */
static bool bulk_operation(Parser *p, Span at, Value *out, unsigned depth) {
  Value to, place, from;
  if (!expression(p, &to, depth + 1) || !require(p, &to, VIEW, to.at) ||
      !need(p, ',') || !expression(p, &place, depth + 1) ||
      !require(p, &place, U64, place.at) || !need(p, ',') ||
      !expression(p, &from, depth + 1) || !require(p, &from, VIEW, from.at) ||
      !need(p, ')'))
    return false;
  if (!unify(&p->types, to.elem, U8) || !unify(&p->types, from.elem, U8))
    return fail(p, 208, at, "type mismatch");
  written(p, to.root);
  Inst i = {.op = PUT_BYTES, .type = BOOL, .at = at, .n = 3};
  i.arg[0] = to.reg;
  i.arg[1] = place.reg;
  i.arg[2] = from.reg;
  return emit(p, i, out);
}
/* Read-only bulk byte searches, counts and comparisons on byte parameters. */
static bool bulk_read_operation(Parser *p, unsigned op, Span at, Value *out,
                                unsigned depth) {
  Value a, b, c;
  if (op != EQUAL_BYTES && op != PREFIX_BYTES) {
    if (!expression(p, &a, depth + 1) || !require(p, &a, VIEW, a.at) ||
        !need(p, ',') || !expression(p, &b, depth + 1) ||
        !require(p, &b, op == FIND_PAIR ? U16 : U8, b.at) || !need(p, ',') ||
        !expression(p, &c, depth + 1) || !require(p, &c, U64, c.at) ||
        !need(p, ')'))
      return false;
    if (!unify(&p->types, a.elem, U8))
      return fail(p, 208, at, "type mismatch");
    Inst i = {.op = (unsigned char)op, .type = U64, .at = at, .n = 3};
    i.arg[0] = a.reg;
    i.arg[1] = b.reg;
    i.arg[2] = c.reg;
    return emit(p, i, out);
  }
  if (!expression(p, &a, depth + 1) || !require(p, &a, VIEW, a.at) ||
      !need(p, ',') || !expression(p, &b, depth + 1) ||
      !require(p, &b, VIEW, b.at) || !need(p, ')'))
    return false;
  if (!unify(&p->types, a.elem, U8) || !unify(&p->types, b.elem, U8))
    return fail(p, 208, at, "type mismatch");
  Inst i = {.op = (unsigned char)op, .type = BOOL, .at = at, .n = 2};
  i.arg[0] = a.reg;
  i.arg[1] = b.reg;
  return emit(p, i, out);
}
bool host_call(Parser *p, unsigned op, Span at, Value *out, unsigned depth) {
  if (is_host(op))
    return host_operation(p, op, at, out, depth);
  if (is_access(op) || is_net(op) || is_ambient(op))
    return access_operation(p, op, at, out, depth);
  if (is_netx(op))
    return netx_operation(p, op, at, out, depth);
  if (is_store(op))
    return store_operation(p, op, at, out, depth);
  if (op == PUT_BYTES)
    return bulk_operation(p, at, out, depth);
  return bulk_read_operation(p, op, at, out, depth);
}
