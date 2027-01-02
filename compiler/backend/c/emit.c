#include "backend/c/emitter.h"
#include <stdlib.h>
#include <string.h>
/* Every scalar is a uint64_t in canonical form: zero-extended when unsigned or
   bool, sign-extended when signed. Storage is a pointer p and an element count
   n, with elements of their own width and always of an unsigned C type, so no
   signed C arithmetic or conversion happens anywhere. Structs are C structs
   whose layout is asserted to be Erydan's. Control flow uses goto only: C may
   assume some iteration statements terminate, and Erydan loops need not. */
void trap(const Unit *u, unsigned code, Span at) {
  const bool raw = u->mode == MODE_APPLICATION;
  fprintf(u->out, "{%s%s(\"E%u %u %u", u->unwind, raw ? "fputs" : "puts", code,
          at.start, at.end);
  if (foreign(u))
    fprintf(u->out, " m%u", u->module);
  if (raw)
    fprintf(u->out, "\\n\",stderr);exit(%d);}\n", STATUS_TRAP);
  else
    fputs("\");exit(1);}\n", u->out);
}
/* The C type that stores a primitive or enum. */
const char *narrow(const Unit *u, unsigned t) {
  const Type *d = declared(u->p, t);
  switch (type_bytes(d ? d->backing : t)) {
  case 1:
    return "uint8_t";
  case 2:
    return "uint16_t";
  case 4:
    return "uint32_t";
  default:
    return "uint64_t";
  }
}
/* v = the canonical form of a stored scalar, which follows. */
void load(const Unit *u, unsigned j, unsigned type) {
  uint64_t sign = type_sign(type);
  if (sign && type != I64)
    fprintf(u->out, "v%u=((uint64_t)", j);
  else
    fprintf(u->out, "v%u=", j);
}
void loaded(const Unit *u, unsigned type) {
  uint64_t sign = type_sign(type);
  if (sign && type != I64)
    fprintf(u->out, "^UINT64_C(%" PRIu64 "))-UINT64_C(%" PRIu64 ");\n", sign,
            sign);
  else
    fputs(";\n", u->out);
}
/* The conversion that narrows a canonical scalar for storage. */
void stored(const Unit *u, unsigned type, unsigned from) {
  const Type *d = declared(u->p, type);
  if (type_bytes(d ? d->backing : type) == 8)
    fprintf(u->out, "v%u;\n", from);
  else
    fprintf(u->out, "(%s)v%u;\n", narrow(u, type), from);
}
static bool instruction(const Unit *u, const Inst *i, unsigned j) {
  FILE *out = u->out;
  unsigned a = 0, b = 0;
  if (i->op >= ADD && i->op <= GE) {
    a = i->arg[0];
    b = i->arg[1];
  }
  switch (i->op) {
  case CONSTANT:
    if (uses_v(u, j))
      fprintf(out, "v%u=UINT64_C(%" PRIu64 ");\n", j, i->value);
    return true;
  case ADD:
    if (i->type != U64) {
      integer(u, i, j);
      return true;
    }
    fprintf(out, "if(UINT64_MAX-v%u<v%u)", a, b);
    trap(u, 401, i->at);
    break;
  case SUB:
    if (i->type != U64) {
      integer(u, i, j);
      return true;
    }
    fprintf(out, "if(v%u<v%u)", a, b);
    trap(u, 401, i->at);
    break;
  case MUL:
    if (i->type != U64) {
      integer(u, i, j);
      return true;
    }
    fprintf(out, "if(v%u!=0&&v%u>UINT64_MAX/v%u)", b, a, b);
    trap(u, 401, i->at);
    break;
  case DIV:
  case REM:
    if (i->type != U64) {
      integer(u, i, j);
      return true;
    }
    fprintf(out, "if(v%u==0)", b);
    trap(u, 402, i->at);
    break;
  case EQ:
  case NE:
    break;
  case LT:
  case LE:
  case GT:
  case GE:
    if (is_signed(i->elem)) {
      if (uses_v(u, j)) {
        const char *flip = "UINT64_C(9223372036854775808)";
        fprintf(out, "v%u=(v%u^%s)%s(v%u^%s);\n", j, a, flip, infix(i->op), b,
                flip);
      }
      return true;
    }
    break;
  case BAND:
  case BOR:
  case BXOR:
    if (uses_v(u, j))
      fprintf(out, "v%u=v%u%sv%u;\n", j, (unsigned)i->arg[0], infix(i->op),
              (unsigned)i->arg[1]);
    return true;
  case SHL:
  case SHR:
  case BNOT:
  case NEG:
  case WADD:
  case WSUB:
  case WMUL:
    integer(u, i, j);
    return true;
  case CAST:
    conversion(u, i, j);
    return true;
  case SIZE_OF:
  case ALIGN_OF: {
    if (uses_v(u, j)) {
      Shape s = shape_of(u->p, u->layout, i->target);
      fprintf(out, "v%u=UINT64_C(%u);\n", j,
              (unsigned)(i->op == SIZE_OF ? s.size : s.align));
    }
    return true;
  }
  case MAKE:
  case FIELD:
  case INSERT:
    aggregate(u, i, j);
    return true;
  case NOT:
    if (uses_v(u, j))
      fprintf(out, "v%u=!v%u;\n", j, (unsigned)i->arg[0]);
    return true;
  case LOAD:
    if (uses_v(u, j))
      fprintf(out, "v%u=s%u;\n", j, (unsigned)i->target);
    return true;
  case STORE:
    if (uses_slot(u, i->target))
      fprintf(out, "s%u=v%u;\n", (unsigned)i->target, (unsigned)i->arg[0]);
    return true;
  case CALL:
    call(u, i, j);
    return true;
  default:
    return memory(u, i, j);
  }
  if (uses_v(u, j))
    fprintf(out, "v%u=v%u%sv%u;\n", j, a, infix(i->op), b);
  return true;
}
void value_type(const Unit *u, unsigned t) {
  if (is_struct(u->p, t))
    fprintf(u->out, "t%u", t);
  else if (t == HEAP)
    fputs("ery_own", u->out);
  else if (t == UNIT)
    fputs("void", u->out);
  else
    fputs("uint64_t", u->out);
}
/* A register, prefix v, or a slot, prefix s. */
static void variable(const Unit *u, unsigned t, char prefix, unsigned n) {
  if (is_struct(u->p, t))
    fprintf(u->out, "t%u %c%u={0};\n", t, prefix, n);
  else
    fprintf(u->out, prefix == 'v' ? "uint64_t v%u=0;\n" : "uint64_t s%u=0;\n",
            n);
}
static bool pure_op(const Unit *u, const Inst *i) {
  switch (i->op) {
  case CONSTANT:
  case EQ:
  case NE:
  case LT:
  case LE:
  case GT:
  case GE:
  case BAND:
  case BOR:
  case BXOR:
  case BNOT:
  case WADD:
  case WSUB:
  case WMUL:
  case SIZE_OF:
  case ALIGN_OF:
  case NOT:
  case LOAD:
  case FIELD:
  case EXTRACT:
  case LEN:
    return true;
  case MAKE:
  case INSERT:
    return !owned_by(u, i->type);
  default:
    return false;
  }
}
static bool mark_bit(unsigned char *slot, unsigned char bit) {
  if ((*slot & bit) == bit)
    return false;
  *slot |= bit;
  return true;
}
/* Marks of register r that a statement reads. A value has USE_V only, so any
   mark stands for it. */
static bool mark_reg(const Unit *u, unsigned char *reg_use, unsigned r,
                     unsigned char bits) {
  if (r < u->reg_base || !bits)
    return false;
  return mark_bit(&reg_use[r - u->reg_base],
                  reference(u->p->ins[r].type) ? bits : USE_V);
}
/* What the statements of instruction j read, when `used` of its result is
   read. It follows the emitters: a check reads its operands in any case, and
   what computes an unread result is not written. An operand marked here and
   read by nothing would be a variable that is set and never used. */
static bool operand_reads(const Unit *u, const Inst *i, unsigned char used,
                          unsigned char *reg_use) {
  const IR *p = u->p;
  const unsigned a = i->arg[0];
  const unsigned char all = USE_P | USE_N, value = used & USE_V;
  bool changed = false;
  switch (i->op) {
  case LEN:
  case DROP:
    return mark_reg(u, reg_use, a, USE_N);
  case MOVE:
    return mark_reg(u, reg_use, a, used);
  case REFILL:
    return mark_reg(u, reg_use, i->arg[1], reg_use[a - u->reg_base]);
  case DIV:
  case REM:
    if (value || is_signed(i->type))
      changed |= mark_reg(u, reg_use, a, all);
    return mark_reg(u, reg_use, i->arg[1], all) || changed;
  case SHR:
    if (value)
      changed |= mark_reg(u, reg_use, a, all);
    return mark_reg(u, reg_use, i->arg[1], all) || changed;
  case CAST:
    return (value || conversion_checks(u, i)) && mark_reg(u, reg_use, a, all);
  case INDEX:
  case SLICE: {
    /* The check reads the length, only the element or window the address. */
    const bool address = i->op == INDEX ? value : (used & USE_P) != 0;
    changed |= mark_reg(u, reg_use, a, address ? all : USE_N);
    for (unsigned x = 1; x < i->n; x++)
      changed |= mark_reg(u, reg_use, i->arg[x], all);
    return changed;
  }
  case MAKE: {
    const unsigned count_ = p->types[i->type - TYPE_FIRST].count;
    for (unsigned k = 0; k < count_; k++)
      changed |= mark_reg(u, reg_use, p->operands[a + k], all);
    return changed;
  }
  case CALL: {
    const Inst *param = &p->ins[p->f[i->target].first];
    for (unsigned x = 0; x < i->n; x++)
      changed |= mark_reg(u, reg_use, i->arg[x],
                          reference(param[x].type) ? all : USE_V);
    return changed;
  }
  default:
    for (unsigned x = 0; x < i->n; x++)
      changed |= mark_reg(u, reg_use, i->arg[x], all);
    return changed;
  }
}
static void mark_reads(const Unit *u, const Function *f,
                       unsigned char *reg_use, unsigned char *slot_use) {
  const IR *p = u->p;
  const unsigned nf = f->end - f->first, ns = f->slot_end - f->slot;
  if (nf)
    memset(reg_use, 0, nf);
  if (ns)
    memset(slot_use, 0, ns);
  for (unsigned n = f->block; n < f->block_end; n++) {
    const Block *b = &p->blocks[n];
    if (b->term == BRANCH)
      mark_reg(u, reg_use, b->value, USE_V);
    else if (b->term == RETURN && f->returns != UNIT)
      mark_reg(u, reg_use, b->value, USE_P | USE_N);
  }
  /* Fixed-point pass: pure instructions only pull in their operands if their
     result is read. */
  bool changed = true;
  while (changed) {
    changed = false;
    for (unsigned j = f->first; j < f->end; j++) {
      const Inst *i = &p->ins[j];
      const unsigned char used = reg_use[j - f->first];
      if (i->op == PARAM)
        continue;
      if (i->op == STORE) {
        if (slot_use[i->target - f->slot])
          changed |= mark_reg(u, reg_use, i->arg[0], USE_P | USE_N);
      } else if (pure_op(u, i) && !(used & USE_V))
        continue;
      else if (i->op == LOAD)
        changed |= mark_bit(&slot_use[i->target - f->slot], 1);
      else
        changed |= operand_reads(u, i, used, reg_use);
    }
  }
}
static void declarations(const Unit *u, const Function *f) {
  const IR *p = u->p;
  for (unsigned j = f->first; j < f->end; j++) {
    const Inst *i = &p->ins[j];
    if (i->op == ARRAY || i->op == COPY) {
      const Inst *s = i;
      while (s->op == COPY)
        s = &p->ins[s->arg[0]];
      /* C has no zero-length array. */
      fprintf(u->out, "%s a%u[%" PRIu64 "];\n", narrow(u, i->elem), j,
              s->value ? s->value : 1);
    }
    if (i->op == REGION_ENTER)
      fprintf(u->out, "size_t m%u=0;\n", (unsigned)i->target);
    if (i->op == PARAM)
      continue;
    if (reference(i->type)) {
      if (uses_p(u, j))
        fprintf(u->out, "%s%s *p%u=0;", i->type == VIEW ? "const " : "",
                narrow(u, i->elem), j);
      if (uses_n(u, j))
        fprintf(u->out, "uint64_t n%u=0;", j);
      if (uses_p(u, j) || uses_n(u, j))
        fputc('\n', u->out);
    } else if (i->type && i->type != UNIT && uses_v(u, j))
      variable(u, i->type, 'v', j);
  }
  for (unsigned s = f->slot; s < f->slot_end; s++)
    if (uses_slot(u, s))
      variable(u, p->slots[s], 's', s);
}
static bool function(Unit *u, unsigned k, unsigned char *reg_use,
                     unsigned char *slot_use) {
  FILE *out = u->out;
  const IR *p = u->p;
  const Function *f = &p->f[k];
  u->reg_use = reg_use;
  u->reg_base = f->first;
  u->slot_use = slot_use;
  u->slot_base = f->slot;
  mark_reads(u, f, reg_use, slot_use);
  fputs("static ", out);
  value_type(u, f->returns);
  fprintf(out, " f%u(", k);
  if (!f->arity)
    fputs("void", out);
  for (unsigned x = 0; x < f->arity; x++) {
    unsigned r = f->first + x;
    fputs(x ? "," : "", out);
    if (reference(p->ins[r].type))
      fprintf(out, "%s%s *p%u,uint64_t n%u",
              p->ins[r].type == VIEW ? "const " : "", narrow(u, p->ins[r].elem),
              r, r);
    else {
      value_type(u, p->ins[r].type);
      fprintf(out, " v%u", r);
    }
  }
  fputs("){\n", out);
  declarations(u, f);
  for (unsigned n = f->block; n < f->block_end; n++) {
    const Block *b = &p->blocks[n];
    /* Every block but the entry is some terminator's target. */
    if (n != f->block)
      fprintf(out, "b%u:;\n", n);
    for (unsigned j = b->first; j < b->end; j++)
      if (p->ins[j].op != PARAM && !instruction(u, &p->ins[j], j))
        return false;
    switch (b->term) {
    case JUMP:
      fprintf(out, "goto b%u;\n", (unsigned)b->to);
      break;
    case BRANCH:
      fprintf(out, "if(v%u)goto b%u;\ngoto b%u;\n", (unsigned)b->value,
              (unsigned)b->to, (unsigned)b->other);
      break;
    case RETURN:
      give_back(u, f, b->value);
      break;
    default:
      return false;
    }
  }
  fputs("}\n", out);
  return true;
}
/* Structs in declaration order, each checked against the computed layout, and
   one membership test per enum that a CAST targets. */
static void declared_types(const Unit *u, const bool enum_used[TYPES]) {
  const IR *p = u->p;
  FILE *out = u->out;
  for (unsigned k = 0; k < p->nt; k++) {
    const Type *d = &p->types[k];
    unsigned id = TYPE_FIRST + k;
    if (d->kind == ENUM) {
      if (!enum_used[k])
        continue;
      fprintf(out, "static inline int ery_is_t%u(uint64_t x){\nswitch(x){\n",
              id);
      for (unsigned j = 0; j < d->count; j++)
        fprintf(out, "case UINT64_C(%" PRIu64 "):\n",
                p->variant_value[d->first + j]);
      fputs("return 1;\ndefault:\nreturn 0;\n}\n}\n", out);
      continue;
    }
    fputs("typedef struct{\n", out);
    for (unsigned j = 0; j < d->count; j++) {
      unsigned t = p->field_type[d->first + j];
      if (is_struct(p, t))
        fprintf(out, "t%u f%u;\n", t, j);
      else if (t >= BUFFER)
        fprintf(out, "ery_own f%u;\n", j);
      else
        fprintf(out, "%s%s f%u;\n",
                shape_of(p, u->layout, t).align == 8 ? "_Alignas(8) " : "",
                narrow(u, t), j);
    }
    const Shape *s = &u->layout->type[k];
    fprintf(out, "}t%u;\n_Static_assert(sizeof(t%u)==%u&&_Alignof(t%u)==%u", id,
            id, (unsigned)s->size, id, (unsigned)s->align);
    for (unsigned j = 0; j < d->count; j++)
      fprintf(out, "&&offsetof(t%u,f%u)==%u", id, j,
              (unsigned)u->layout->offset[d->first + j]);
    fputs(",\"layout\");\n", out);
  }
}
/* Runs main and ends as the mode says. A program that writes to a stream nobody
   reads is told so, and is not ended by a signal. One that uses arguments,
   files or sockets is told as much of a file that may not grow. */
static void entry_point(const Unit *u, Reach reach) {
  FILE *out = u->out;
  fputs(reach.arguments ? "int main(int argc,char **argv){\n"
                        : "int main(void){\n",
        out);
  fputs("#ifdef SIGPIPE\nsignal(SIGPIPE,SIG_IGN);\n#endif\n", out);
  if (reach.arguments || reach.reads || reach.creates || reach.store_read ||
      reach.store_commit || u->network)
    fputs("#ifdef SIGXFSZ\nsignal(SIGXFSZ,SIG_IGN);\n#endif\n", out);
  if (reach.arguments)
    fputs("ery_count=argc>1?(uint64_t)argc-1:0;\nery_given=argv+1;\n", out);
  if (reach.store_read || reach.store_commit)
    fputs("ery_store_open();\n", out);
  if (u->mode == MODE_APPLICATION)
    fprintf(out, "const uint64_t r=f%u();\nreturn r>%d?%d:(int)r;\n}\n",
            u->p->main_id, STATUS_LAST, STATUS_RANGE);
  else
    fprintf(out,
            "return printf(\"%%\" PRIu64 \"\\n\",f%u())<0||fflush(stdout)"
            "?2:0;\n}\n",
            u->p->main_id);
}
/* Without `part` a whole program. With it, which is the source of the root
   module, the functions that it makes public. */
static bool emit(const Program *program, Mode mode, const Source *part,
                 FILE *out) {
  const IR *p = &program->ir;
  Layout layout;
  if (p->nt)
    layout_all(p, &layout);
  Unit u = {.out = out,
            .p = p,
            .layout = &layout,
            .root = NULL,
            .transit = 1,
            .network = uses_network(program),
            .netx = uses_netx(program),
            .modules = module_count(p),
            .mode = mode};
  bool reads = false, writes = false, puts = false;
  bool written = true, used[PROGRAM_FUNCS], enum_used[TYPES] = {false};
  unsigned bulk_reads = 0; /* a bit for each that is written */
  Reach reach = {0};
  bool structs = false, words = false, typed = false;
  unsigned max_ops = 0, max_slots = 0;
  for (unsigned k = 0; k < p->nt; k++)
    structs |= p->types[k].kind == STRUCT;
  for (unsigned k = 0; k < p->nfields; k++)
    u.handles |= p->field_type[k] >= BUFFER;
  if (u.handles)
    for (unsigned k = 0; k < p->nf; k++) {
      unsigned back = owned_by(&u, p->f[k].returns);
      u.transit = back > u.transit ? back : u.transit;
    }
  for (unsigned j = 0; j < p->count; j++) {
    const Inst *i = &p->ins[j];
    if (i->type == HEAP || (u.handles && owned_by(&u, i->type)))
      u.owners += owned_by(&u, i->type);
    reads |= i->op == READ_IN;
    writes |= i->op == WRITE_OUT || i->op == WRITE_ERR;
    reach.arguments |= i->op == ARG_COUNT || i->op == ARG_GET;
    reach.reads |= i->op == READ_FILE;
    reach.creates |= i->op == CREATE_FILE;
    reach.store_read |= i->op == STORE_READ;
    reach.store_commit |= i->op == STORE_COMMIT;
    words |= i->op == ALLOC && i->elem == U64;
    typed |= i->op == ALLOC && i->elem != U64;
  }
  if (part)
    part_reach(program, used);
  for (unsigned k = 0; k < p->nf; k++) {
    if (part && !used[k])
      continue;
    const unsigned ops = p->f[k].end - p->f[k].first,
                   slots = p->f[k].slot_end - p->f[k].slot;
    if (ops > max_ops)
      max_ops = ops;
    if (slots > max_slots)
      max_slots = slots;
    for (unsigned j = p->f[k].first; j < p->f[k].end; j++) {
      const Inst *i = &p->ins[j];
      const unsigned op = i->op;
      puts |= op == PUT_BYTES;
      bulk_reads |= is_bulk_read(op) ? 1u << (op - FIND_BYTE) : 0;
      if (op == CAST && declared(p, i->type))
        enum_used[i->type - TYPE_FIRST] = true;
    }
  }
  uint32_t *root = NULL;
  if (u.owners) {
    root = malloc((size_t)p->count * sizeof *root);
    if (!root)
      return false;
    unsigned place = 0;
    for (unsigned j = 0; j < p->count; j++) {
      const Inst *i = &p->ins[j];
      if (i->type == HEAP || (u.handles && owned_by(&u, i->type))) {
        root[j] = u.transit + place;
        place += owned_by(&u, i->type);
      }
    }
    u.root = root;
  }
  unsigned char *reg_use = max_ops ? malloc(max_ops) : NULL,
                *slot_use = max_slots ? malloc(max_slots) : NULL;
  if ((max_ops && !reg_use) || (max_slots && !slot_use)) {
    free(root);
    free(reg_use);
    free(slot_use);
    return false;
  }
  /* The signed helpers that are called: a product is checked in any case, a
     quotient and a remainder only where they are read. */
  unsigned signs = 0;
  for (unsigned k = 0; k < p->nf; k++) {
    const Function *f = &p->f[k];
    if (part && !used[k])
      continue;
    u.reg_base = f->first;
    mark_reads(&u, f, reg_use, slot_use);
    for (unsigned j = f->first; j < f->end; j++) {
      const Inst *i = &p->ins[j];
      if (!is_signed(i->type))
        continue;
      if (i->op == MUL)
        signs |= SIGNED_MUL;
      else if (i->op == DIV && (reg_use[j - f->first] & USE_V))
        signs |= SIGNED_DIV;
      else if (i->op == REM && (reg_use[j - f->first] & USE_V))
        signs |= SIGNED_REM;
    }
  }
  u.unwind = u.owners ? "ery_unwind();" : p->nr ? "ery_release(0);" : "";
  const bool host = reads || writes, files = reach.reads || reach.creates,
             store = reach.store_read || reach.store_commit,
             access = files || store || reach.arguments || u.network;
  if (files || store || u.network) /* where some systems keep O_NOFOLLOW and queues */
    fputs("#ifdef __APPLE__\n#define _DARWIN_C_SOURCE\n#endif\n", out);
  if (host || access || mode == MODE_APPLICATION)
    fputs("#define _POSIX_C_SOURCE 200809L\n#include <signal.h>\n", out);
  if (host || files || store || u.network)
    fputs("#include <errno.h>\n#include <unistd.h>\n", out);
  if (files || store || u.network)
    fputs("#include <fcntl.h>\n", out);
  if (files || store)
    fputs("#include <sys/stat.h>\n", out);
  if (store)
    fputs("#include <sys/file.h>\n", out);
  if (u.network)
    fputs("#include <netinet/in.h>\n#include <poll.h>\n"
          "#include <sys/socket.h>\n#include <time.h>\n",
          out);
  if (u.netx)
    netx_headers(out);
  fputs("#include <inttypes.h>\n#include <stdio.h>\n#include <stdlib.h>\n"
        "#include <string.h>\n",
        out);
  if (u.network)
    queue_choice(out);
  if (structs)
    fputs("#include <stddef.h>\n", out);
  if (p->nr || u.owners)
    runtime(&u);
  else {
    if (u.handles)
      handle_type(&u);
    if (u.network)
      socket_places(out);
  }
  if (p->nr)
    allocators(&u, words || !typed, typed);
  if (u.owners)
    owned(&u);
  if (signs)
    helpers(out, signs);
  if (puts)
    bulk(out);
  if (bulk_reads)
    bulk_read_helpers(out, bulk_reads);
  if (host)
    streams(out, reads, writes);
  access_functions(out, reach);
  store_functions(out, reach);
  if (u.network)
    network_functions(&u);
  if (u.netx)
    netx_functions(out);
  declared_types(&u, enum_used);
  for (unsigned k = 0; written && k < p->nf; k++) {
    if (part && !used[k])
      continue;
    u.module = p->f[k].module;
    written = function(&u, k, reg_use, slot_use);
  }
  free(root);
  free(reg_use);
  free(slot_use);
  if (!written)
    return false;
  if (part)
    part_functions(&u, part);
  else if (host || access || mode == MODE_APPLICATION)
    entry_point(&u, reach);
  else
    fprintf(
        out,
        "int main(void){return printf(\"%%\" PRIu64 \"\\n\",f%u())<0?2:0;}\n",
        p->main_id);
  return !ferror(out);
}
bool emit_c_mode(const Program *program, Mode mode, FILE *out) {
  /* Random bytes, the time of day and settings are native alone (ADR 039). */
  return !uses_ambient(program) && emit(program, mode, NULL, out);
}
bool emit_c_part(const Program *program, const Source *root, FILE *out) {
  return part_allowed(program) && emit(program, MODE_APPLICATION, root, out);
}
bool emit_c(const Program *program, FILE *out) {
  return emit_c_mode(program, MODE_RESULT, out);
}
