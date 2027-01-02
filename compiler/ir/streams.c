/* What of the host a program can reach: streams, arguments, files, sockets and
   the clock. Asked of the instructions each time and recorded nowhere. */
#include "ir/internal.h"
#include <string.h>
bool uses_streams(const Program *program) {
  const IR *p = &program->ir;
  for (unsigned j = 0; j < p->count; j++)
    if (is_host(p->ins[j].op))
      return true;
  return false;
}
bool uses_network(const Program *program) {
  const IR *p = &program->ir;
  for (unsigned j = 0; j < p->count; j++)
    if (is_net(p->ins[j].op) || is_netx(p->ins[j].op))
      return true;
  return false;
}
bool uses_netx(const Program *program) {
  const IR *p = &program->ir;
  for (unsigned j = 0; j < p->count; j++)
    if (is_netx(p->ins[j].op))
      return true;
  return false;
}
bool uses_store(const Program *program) {
  const IR *p = &program->ir;
  for (unsigned j = 0; j < p->count; j++)
    if (is_store(p->ins[j].op))
      return true;
  return false;
}
bool uses_ambient(const Program *program) {
  const IR *p = &program->ir;
  for (unsigned j = 0; j < p->count; j++)
    if (is_ambient(p->ins[j].op))
      return true;
  return false;
}
/* The first and last operation of each effect. */
static const unsigned char range[][2] = {
    [EFFECT_ARGUMENTS] = {ARG_COUNT, ARG_GET},
    [EFFECT_READ_FILE] = {READ_FILE, READ_FILE},
    [EFFECT_CREATE_FILE] = {CREATE_FILE, CREATE_FILE},
    [EFFECT_CLOCK] = {CLOCK, CLOCK},
    [EFFECT_LISTEN] = {NET_LISTEN, NET_LISTEN},
    [EFFECT_CONNECT] = {NET_CONNECT, NET_CONNECT},
    [EFFECT_STORE_READ] = {STORE_READ, STORE_READ},
    [EFFECT_STORE_COMMIT] = {STORE_COMMIT, STORE_COMMIT},
    [EFFECT_ENTROPY] = {ENTROPY, ENTROPY},
    [EFFECT_WALL_CLOCK] = {WALL_CLOCK, WALL_CLOCK},
    [EFFECT_SETTING] = {SETTING, SETTING}};
bool uses_effect(const Program *program, Effect effect) {
  const IR *p = &program->ir;
  for (unsigned j = 0; j < p->count; j++) {
    const unsigned op = p->ins[j].op;
    if ((op >= range[effect][0] && op <= range[effect][1]) ||
        (effect == EFFECT_LISTEN && op == NETX_BIND) ||
        (effect == EFFECT_CONNECT &&
         (op == NETX_CONNECT || op == NETX_RESOLVE)))
      return true;
  }
  return false;
}
/* Whether main can reach an operation from `first` to `last`. Every call names
   an earlier function, so one pass from main down finds all. */
static bool reaches(const IR *p, unsigned first, unsigned last,
                    unsigned extra1, unsigned extra2) {
  bool reached[PROGRAM_FUNCS] = {false};
  reached[p->main_id] = true;
  for (unsigned k = p->main_id + 1; k-- > 0;)
    for (unsigned j = p->f[k].first; reached[k] && j < p->f[k].end; j++) {
      const unsigned op = p->ins[j].op;
      if ((op >= first && op <= last) || (extra1 && op == extra1) ||
          (extra2 && op == extra2))
        return true;
      if (op == CALL)
        reached[p->ins[j].target] = true;
    }
  return false;
}
bool reaches_stream(const Program *program, Stream stream) {
  static const unsigned char op[] = {[STREAM_IN] = READ_IN,
                                     [STREAM_OUT] = WRITE_OUT,
                                     [STREAM_ERR] = WRITE_ERR};
  return reaches(&program->ir, op[stream], op[stream], 0, 0);
}
bool reaches_effect(const Program *program, Effect effect) {
  unsigned e1 = 0, e2 = 0;
  if (effect == EFFECT_LISTEN)
    e1 = NETX_BIND;
  else if (effect == EFFECT_CONNECT) {
    e1 = NETX_CONNECT;
    e2 = NETX_RESOLVE;
  }
  return reaches(&program->ir, range[effect][0], range[effect][1], e1, e2);
}
/* What is known of the flags of a connection: that they are without the one for
   TLS, or the parameters that decide it, one bit each, or nothing. */
enum { FLAG_TLS = 1, UNKNOWN = 1 << ARGS };
static unsigned decides_tls(const IR *p, const Function *f, unsigned r) {
  const Inst *i = &p->ins[r];
  if (i->op == PARAM)
    return 1u << (r - f->first);
  if (i->op == CALL) { /* of a function that only gives a number, as the names
                          of the flags are */
    f = &p->f[i->target];
    const Block *b = &p->blocks[f->block];
    if (f->block_end - f->block != 1 || b->term != RETURN)
      return UNKNOWN;
    i = &p->ins[b->value];
  }
  return i->op == CONSTANT && !(i->value & FLAG_TLS) ? 0 : UNKNOWN;
}
bool needs_tls(const Program *program) {
  const IR *p = &program->ir;
  bool reached[PROGRAM_FUNCS] = {false};
  /* One bit for each parameter that becomes the flags of a connection. */
  uint16_t flags[PROGRAM_FUNCS] = {0};
  if (reaches(p, NETX_TLS_CONFIG, NETX_TLS_CONFIG, 0, 0))
    return true;
  reached[p->main_id] = true;
  for (unsigned k = p->main_id + 1; k-- > 0;)
    for (unsigned j = p->f[k].first; reached[k] && j < p->f[k].end; j++)
      if (p->ins[j].op == CALL)
        reached[p->ins[j].target] = true;
  /* A call names an earlier function, so what its parameters are is known. */
  for (unsigned k = 0; k <= p->main_id; k++) {
    const Function *f = &p->f[k];
    for (unsigned j = f->first; reached[k] && j < f->end; j++) {
      const Inst *i = &p->ins[j];
      const unsigned at = i->op == NETX_CONNECT ? 4
                          : i->op == CALL       ? flags[i->target]
                                                : 0;
      for (unsigned a = 0; a < i->n && at >> a; a++) {
        const unsigned by = at >> a & 1 ? decides_tls(p, f, i->arg[a]) : 0;
        if (by == UNKNOWN)
          return true;
        flags[k] |= (uint16_t)by;
      }
    }
  }
  return false;
}
