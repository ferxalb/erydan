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
/* Whether text is an address that every system reads alike: nothing, `::`,
   `::1` or four numbers up to 255 with dots between them. */
static bool plain_address(const unsigned char *t, unsigned n) {
  if (!n || (n >= 2 && n <= 3 && !memcmp(t, "::1", n)))
    return true;
  unsigned dots = 0, digits = 0, value = 0;
  for (unsigned k = 0; k < n; k++) {
    if (t[k] == '.' && digits && dots < 3)
      dots++, digits = value = 0;
    else if (t[k] >= '0' && t[k] <= '9' && !(digits && !value)) {
      digits++;
      if ((value = value * 10 + t[k] - '0') > 255)
        return false;
    } else
      return false;
  }
  return dots == 3 && digits;
}
/* Whether register `r` is the whole of an array that holds such an address and
   is only ever given these bytes, as one that a literal makes. */
static bool spelled_address(const IR *p, const Function *f, unsigned r) {
  enum { LONGEST = 15 };
  const Inst *view = &p->ins[r];
  if (view->op != SLICE)
    return false;
  const unsigned from = view->arg[0];
  const Inst *array = &p->ins[from], *low = &p->ins[view->arg[1]],
             *high = &p->ins[view->arg[2]];
  if (array->op != ARRAY || array->value > LONGEST || low->op != CONSTANT ||
      low->value ||
      (high->op == CONSTANT ? high->value != array->value
                            : high->op != LEN || high->arg[0] != from))
    return false;
  unsigned char text[LONGEST];
  unsigned n = 0, uses = 0;
  for (unsigned j = from + 1; j < f->end; j++) {
    const Inst *i = &p->ins[j];
    if (i->op == CONSTANT || i->op == MAKE)
      continue; /* neither has a register in `arg` that can name storage */
    /* Another view could write to it, and so could another use of this one. */
    for (unsigned k = 0; k < i->n; k++)
      if ((i->arg[k] == r && uses++) ||
          (i->arg[k] == from &&
           (k || (i->op != SET && i->op != LEN && i->op != INDEX && j != r))))
        return false;
    if (i->op != SET || i->arg[0] != from)
      continue;
    const Inst *at = &p->ins[i->arg[1]], *byte = &p->ins[i->arg[2]];
    if (n == array->value || at->op != CONSTANT || at->value != n ||
        byte->op != CONSTANT)
      return false;
    text[n++] = (unsigned char)byte->value;
  }
  return n == array->value && plain_address(text, n);
}
bool needs_names(const Program *program) {
  const IR *p = &program->ir;
  bool reached[PROGRAM_FUNCS] = {false};
  /* One bit for each parameter that becomes the host of a listener. */
  uint16_t host[PROGRAM_FUNCS] = {0};
  if (reaches(p, NETX_CONNECT, NETX_CONNECT, NETX_RESOLVE, NETX_TLS_CONFIG))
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
      const unsigned hosts = i->op == NETX_BIND ? 1
                             : i->op == CALL    ? host[i->target]
                                                : 0;
      for (unsigned a = 0; a < i->n && hosts >> a; a++) {
        if (!(hosts >> a & 1))
          continue;
        if (p->ins[i->arg[a]].op == PARAM)
          host[k] |= (uint16_t)(1u << (i->arg[a] - f->first));
        else if (!spelled_address(p, f, i->arg[a]))
          return true;
      }
    }
  }
  return false;
}
