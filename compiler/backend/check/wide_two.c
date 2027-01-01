/* Independent checker for two-slice wide byte loops (reads src[i], writes
   dst[i], and may add 0..255 to up to four u64 sums). Runs the loop turn in
   EryIR for all 256 byte values, verifies the runtime overlap and length checks
   (dst < src || dst - src >= 16, counter + 16 <= src_len and <= dst_len, all
   sizes and sums below 2^55), and symbolically executes the SSE2 loop body for
   all 256 values. */
#include "backend/check/witness.h"
#include <string.h>
enum { CASES = 256, LANES = 16, SUMS = 4, LONGEST = 128, HOPS = 40, NAMES = 16 };
static const uint32_t ALONE = UINT32_MAX, LENGTH = UINT32_MAX - 1;
typedef struct {
  bool has;
  uint32_t from;
  uint64_t n;
} Content;
typedef struct {
  Witness *w;
  unsigned head;
  unsigned src, dst, cond;
  uint32_t counter;
  uint32_t slot[NAMES];
  Content in[NAMES], reg[LONGEST];
  unsigned of[LONGEST], nslots, nregs;
  unsigned out;
  bool wrote;
  unsigned now;
  uint32_t grown[NAMES];
  unsigned ngrown;
} Turn;
static Content content_of(const Turn *t, unsigned reg) {
  const Inst *i = &t->w->p->ins[reg];
  if (i->op == CONSTANT)
    return (Content){true, ALONE, i->value};
  for (unsigned k = t->nregs; k-- > 0;)
    if (t->of[k] == reg)
      return t->reg[k];
  return (Content){0};
}
static Content *slot_of(Turn *t, uint32_t slot) {
  for (unsigned k = 0; k < t->nslots; k++)
    if (t->slot[k] == slot)
      return &t->in[k];
  if (t->nslots == NAMES)
    return NULL;
  t->slot[t->nslots] = slot;
  t->in[t->nslots] = (Content){true, slot, 0};
  return &t->in[t->nslots++];
}
static bool natural(unsigned type) {
  return type == BOOL || type == U8 || type == U16 || type == U32 ||
         type == U64;
}
static uint64_t highest(unsigned type) {
  return type == BOOL  ? 1
         : type == U8  ? UINT8_MAX
         : type == U16 ? UINT16_MAX
         : type == U32 ? UINT32_MAX
                       : UINT64_MAX;
}
static Content operate(const Inst *i, uint64_t x, uint64_t y) {
  const uint64_t top = highest(i->type);
  Content r = {true, ALONE, 0};
  switch (i->op) {
  case ADD:
    r.has = x <= top && y <= top - x;
    r.n = x + y;
    break;
  case SUB:
    r.has = y <= x;
    r.n = x - y;
    break;
  case MUL:
    r.has = !y || x <= top / y;
    r.n = x * y;
    break;
  case DIV:
  case REM:
    r.has = y;
    if (y)
      r.n = i->op == DIV ? x / y : x - x / y * y;
    break;
  case EQ:
  case NE:
    r.n = (x == y) == (i->op == EQ);
    break;
  case LT:
  case GE:
    r.n = (x < y) == (i->op == LT);
    break;
  case GT:
  case LE:
    r.n = (x > y) == (i->op == GT);
    break;
  case BAND:
    r.n = x & y;
    break;
  case BOR:
    r.n = x | y;
    break;
  case BXOR:
    r.n = x ^ y;
    break;
  case SHL:
    r.has = y < 64 && top >> y && x <= top >> y;
    r.n = r.has ? x << y : 0;
    break;
  case SHR:
    r.has = y < 64 && top >> y;
    r.n = r.has ? x >> y : 0;
    break;
  case WADD:
    r.n = (x + y) & top;
    break;
  case WSUB:
    r.n = (x - y) & top;
    break;
  case WMUL:
    r.n = (x * y) & top;
    break;
  case NOT:
    r.n = x ^ 1;
    break;
  case BNOT:
    r.n = x ^ top;
    break;
  case CAST:
    r.has = x <= top;
    r.n = x;
    break;
  default:
    r.has = false;
  }
  return r;
}
static bool at_counter(const Turn *t, const Inst *i) {
  const Content k = content_of(t, i->arg[1]);
  return t->counter != ALONE && k.has && k.from == t->counter && !k.n &&
         !i->target;
}
static bool u8_slice(const Turn *t, unsigned reg) {
  return reference(t->w->p->ins[reg].type) && t->w->p->ins[reg].elem == U8;
}
static bool grows_from(Turn *t, uint32_t slot) {
  for (unsigned k = 0; k < t->ngrown; k++)
    if (t->grown[k] == slot)
      return true;
  if (t->ngrown == NAMES)
    return false;
  t->grown[t->ngrown++] = slot;
  return true;
}
static bool carry_out(Turn *t, unsigned at) {
  const Inst *i = &t->w->p->ins[at];
  Content r = {0}, *s;
  switch (i->op) {
  case CONSTANT:
    return natural(i->type);
  case LOAD:
    s = slot_of(t, i->target);
    if (!s || !natural(i->type))
      return false;
    r = *s;
    break;
  case STORE:
    s = slot_of(t, i->target);
    if (!s || !natural(i->elem))
      return false;
    *s = content_of(t, i->arg[0]);
    return s->has && s->from != LENGTH;
  case LEN:
    if (i->target || !u8_slice(t, i->arg[0]))
      return false;
    r = (Content){true, LENGTH, i->arg[0]};
    break;
  case INDEX:
    if (i->type != U8 || !at_counter(t, i) || !u8_slice(t, i->arg[0]) ||
        i->arg[0] == t->dst || (t->src != ALONE && t->src != i->arg[0]))
      return false;
    t->src = i->arg[0];
    r = (Content){true, ALONE, t->now};
    break;
  case SET:
    r = content_of(t, i->arg[2]);
    if (i->elem != U8 || !at_counter(t, i) || !u8_slice(t, i->arg[0]) ||
        i->arg[0] == t->src || (t->dst != ALONE && t->dst != i->arg[0]) ||
        !r.has || r.from != ALONE || r.n >= CASES)
      return false;
    t->dst = i->arg[0];
    t->out = (unsigned)r.n;
    t->wrote = true;
    return true;
  default: {
    if (!i->n || i->n > 2 || !natural(i->type) || (i->elem && !natural(i->elem)))
      return false;
    const Content x = content_of(t, i->arg[0]),
                  y = i->n == 2 ? content_of(t, i->arg[1])
                                : (Content){true, ALONE, 0};
    if (!x.has || !y.has)
      return false;
    if (x.from == ALONE && y.from == ALONE)
      r = operate(i, x.n, y.n);
    else if (i->op == LT && y.from == LENGTH && x.from != ALONE &&
             x.from != LENGTH && !x.n &&
             (t->counter == ALONE || t->counter == x.from) &&
             (t->cond == ALONE || t->cond == (unsigned)y.n)) {
      t->counter = x.from;
      t->cond = (unsigned)y.n;
      r = (Content){true, ALONE, 1};
    } else if (i->op == ADD && i->type == U64 && x.from != LENGTH &&
               y.from != LENGTH && (x.from == ALONE || y.from == ALONE) &&
               x.n < CASES && y.n < CASES && x.n + y.n < CASES) {
      r = (Content){true, x.from == ALONE ? y.from : x.from, x.n + y.n};
      if (r.n && !grows_from(t, r.from))
        return false;
    }
    if (!r.has)
      return false;
  }
  }
  if (t->nregs == LONGEST)
    return false;
  t->of[t->nregs] = at;
  t->reg[t->nregs++] = r;
  return true;
}
static bool turn(Turn *t, unsigned byte) {
  const IR *p = t->w->p;
  unsigned b = t->head;
  t->nregs = t->nslots = 0;
  t->now = byte;
  t->out = 0;
  t->wrote = false;
  for (unsigned hop = 0; hop < HOPS; hop++) {
    for (unsigned at = p->blocks[b].first; at < p->blocks[b].end; at++)
      if (!carry_out(t, at))
        return false;
    if (p->blocks[b].term == JUMP)
      b = p->blocks[b].to;
    else if (p->blocks[b].term == BRANCH) {
      const Content c = content_of(t, p->blocks[b].value);
      if (!c.has || c.from != ALONE)
        return false;
      b = c.n ? p->blocks[b].to : p->blocks[b].other;
    } else
      return false;
    if (b == t->head)
      return t->wrote;
  }
  return false;
}
typedef struct {
  unsigned char becomes[CASES], grows[SUMS][CASES];
  uint32_t sum[SUMS];
  unsigned nsums;
  unsigned src, dst;
  uint32_t counter;
} Deed;
static bool counted(const Witness *w, unsigned head, uint32_t slot) {
  return expects(w, head - w->f->block, w->slot[slot - w->f->slot]);
}
static bool deed_of_two(Witness *w, unsigned head, Deed *e) {
  Turn t = {.w = w,
            .head = head,
            .src = ALONE,
            .dst = ALONE,
            .cond = ALONE,
            .counter = ALONE};
  *e = (Deed){.nsums = 0};
  for (unsigned round = 0; round < 2; round++)
    for (unsigned byte = 0; byte < CASES; byte++) {
      if (!turn(&t, byte) || t.counter == ALONE || t.src == ALONE ||
          t.dst == ALONE || t.src == t.dst ||
          (t.cond != t.src && t.cond != t.dst))
        return false;
      e->becomes[byte] = (unsigned char)t.out;
      if (slot_of(&t, t.counter)->from != t.counter ||
          slot_of(&t, t.counter)->n != 1)
        return false;
      for (unsigned k = 0; k < t.nslots; k++) {
        const uint32_t slot = t.slot[k];
        if (slot == t.counter || !counted(w, head, slot) ||
            (t.in[k].from == slot && !t.in[k].n))
          continue;
        if (t.in[k].from != slot)
          return false;
        unsigned at = 0;
        while (at < e->nsums && e->sum[at] < slot)
          at++;
        if (at < e->nsums && e->sum[at] == slot) {
          e->grows[at][byte] = (unsigned char)t.in[k].n;
          continue;
        }
        if (e->nsums == SUMS)
          return false;
        for (unsigned m = e->nsums++; m > at; m--)
          e->sum[m] = e->sum[m - 1];
        e->sum[at] = slot;
        memset(e->grows, 0, sizeof e->grows);
      }
    }
  for (unsigned k = 0; k < t.ngrown; k++) {
    unsigned at = 0;
    while (at < e->nsums && e->sum[at] != t.grown[k])
      at++;
    if (t.grown[k] != t.counter && at == e->nsums)
      return false;
  }
  e->src = t.src;
  e->dst = t.dst;
  e->counter = t.counter;
  return true;
}
typedef struct {
  enum { UNKNOWN, LANE, TOTAL, SUM } is;
  bool lasts;
  unsigned char lane[CASES];
} Vector;
typedef struct {
  const unsigned char *code;
  uint32_t at, end;
  Vector x[LANES];
} Reader;
static bool same(Reader *r, const unsigned char *want, uint32_t n) {
  if (r->end - r->at < n || memcmp(r->code + r->at, want, n))
    return false;
  r->at += n;
  return true;
}
static bool leap(Reader *r, unsigned condition, int64_t *to) {
  const unsigned char op[] = {0x0f, (unsigned char)(0x80 | condition)};
  if (!same(r, op, 2) || r->end - r->at < 4)
    return false;
  uint32_t v = 0;
  for (unsigned k = 0; k < 4; k++)
    v |= (uint32_t)r->code[r->at++] << (8 * k);
  *to = (int64_t)r->at + (int32_t)v;
  return true;
}
static bool with_rax(Reader *r, unsigned op, unsigned reg, bool into_rax) {
  const unsigned high = reg / 8, low = reg % 8;
  const unsigned char want[] = {
      (unsigned char)(0x48 + (into_rax ? 4 * high : high)), (unsigned char)op,
      (unsigned char)(0xc0 + (into_rax ? 8 * low : low))};
  return same(r, want, sizeof want);
}
static bool with_reg(Reader *r, unsigned op, unsigned to, unsigned from) {
  const unsigned char want[] = {
      (unsigned char)(0x48 + 4 * (from / 8) + (to / 8)), (unsigned char)op,
      (unsigned char)(0xc0 + 8 * (from % 8) + (to % 8))};
  return same(r, want, sizeof want);
}
static bool lea_next(Reader *r, unsigned counter) {
  const unsigned char lea[] = {(unsigned char)(0x48 + counter / 8), 0x8d,
                               (unsigned char)(0x40 + counter % 8)},
                      sib = 0x24, by = LANES;
  return same(r, lea, sizeof lea) &&
         (counter % 8 != R_SP || same(r, &sib, 1)) && same(r, &by, 1);
}
static unsigned sixteen(Reader *r, unsigned op, unsigned base,
                        unsigned counter) {
  const unsigned rex = 2 * (counter / 8) + base / 8;
  unsigned char want[7] = {0xf3};
  unsigned n = 1;
  if (rex)
    want[n++] = (unsigned char)(0x40 + rex);
  want[n++] = 0x0f;
  want[n++] = (unsigned char)op;
  if (r->end - r->at < n + 3)
    return LANES;
  const unsigned form = r->code[r->at + n];
  if ((form & 0xc7) != 0x44)
    return LANES;
  want[n++] = (unsigned char)form;
  want[n++] = (unsigned char)(8 * (counter % 8) + base % 8);
  want[n++] = 0;
  return same(r, want, n) ? form >> 3 & 7 : LANES;
}
static bool two_vectors(Reader *r, unsigned *op, unsigned *to, unsigned *from) {
  uint32_t at = r->at;
  unsigned rex = 0;
  if (r->end - at < 5 || r->code[at++] != 0x66)
    return false;
  if ((r->code[at] & 0xf0) == 0x40)
    rex = r->code[at++];
  if (rex & 0x0a || r->end - at < 3 || r->code[at] != 0x0f ||
      r->code[at + 2] < 0xc0)
    return false;
  *op = r->code[at + 1];
  *to = (r->code[at + 2] >> 3 & 7) + (rex & 4 ? 8 : 0);
  *from = (r->code[at + 2] & 7) + (rex & 1 ? 8 : 0);
  r->at = at + 3;
  return true;
}
static bool empty(const Vector *v) {
  for (unsigned c = 0; c < CASES; c++)
    if (v->lane[c])
      return false;
  return v->is == LANE;
}
static bool constants(Reader *r) {
  unsigned op, to, from;
  for (;;) {
    const uint32_t start = r->at;
    unsigned value = 0;
    if (r->end - r->at >= 5 && r->code[r->at] == 0xb8) {
      const unsigned char *v = r->code + r->at + 1;
      value = *v;
      if (v[1] != value || v[2] != value || v[3] != value)
        return false;
      r->at += 5;
      const unsigned char order = 0;
      if (!two_vectors(r, &op, &to, &from) || op != 0x6e || from != R_AX)
        return false;
      const unsigned x = to;
      if (!two_vectors(r, &op, &to, &from) || op != 0x70 || to != x ||
          from != x || !same(r, &order, 1))
        return false;
    } else if (!two_vectors(r, &op, &to, &from) || op != 0xef || to != from) {
      r->at = start;
      return true;
    }
    if (r->x[to].is != UNKNOWN)
      return false;
    r->x[to].is = LANE;
    r->x[to].lasts = true;
    memset(r->x[to].lane, (int)value, CASES);
  }
}
static bool compute(Reader *r) {
  unsigned op, a, b;
  if (!two_vectors(r, &op, &a, &b))
    return false;
  Vector *to = &r->x[a];
  const Vector *from = &r->x[b];
  if (to->lasts)
    return false;
  if (op == 0x6f) {
    if (from->is != LANE)
      return false;
    memcpy(to->lane, from->lane, CASES);
    to->is = LANE;
    return true;
  }
  if (op == 0xd4) {
    if (to->is != SUM || from->is != TOTAL)
      return false;
    memcpy(to->lane, from->lane, CASES);
    to->is = UNKNOWN;
    return true;
  }
  if (to->is != LANE || from->is != LANE)
    return false;
  if (op == 0xf6) {
    to->is = TOTAL;
    return empty(from);
  }
  for (unsigned c = 0; c < CASES; c++) {
    const unsigned x = to->lane[c], y = from->lane[c];
    unsigned v;
    switch (op) {
    case 0x74:
      v = x == y ? 0xff : 0;
      break;
    case 0xda:
      v = x < y ? x : y;
      break;
    case 0xde:
      v = x > y ? x : y;
      break;
    case 0xdb:
      v = x & y;
      break;
    case 0xdf:
      v = ~x & y;
      break;
    case 0xf8:
      v = x - y;
      break;
    case 0xfc:
      v = x + y;
      break;
    default:
      return false;
    }
    to->lane[c] = (unsigned char)v;
  }
  return true;
}
static unsigned register_of(const Witness *w, unsigned head, uint32_t slot) {
  const uint32_t v = w->slot[slot - w->f->slot], place = w->c->place[v];
  return counted(w, head, slot) && place > PLACE_REG &&
                 place < PLACE_REG + LANES
             ? place - PLACE_REG
             : GENERAL;
}
static const char *differs_two(Reader *r, const Deed *e, unsigned sb,
                               unsigned sl, unsigned db, unsigned dl,
                               unsigned counter, const unsigned sum[SUMS]) {
  static const unsigned char large[] = {0x48, 0xc1, 0xe8, 55};
  static const unsigned char cmp16[] = {0x48, 0x83, 0xf8, LANES};
  const bool same_len = sl == dl;
  int64_t skip_large, skip_overlap, skip_src, skip_dst = 0, exit_src = 0, back;
  bool ok = with_rax(r, 0x89, sl, true) &&
            (same_len || with_rax(r, 0x09, dl, true)) &&
            with_rax(r, 0x09, counter, true);
  for (unsigned k = 0; k < e->nsums; k++)
    ok = ok && with_rax(r, 0x09, sum[k], true);
  if (!ok || !same(r, large, sizeof large) || !leap(r, 5, &skip_large))
    return "a two-slice wide loop begins without its size check";
  /* dst < src || dst - src >= 16 */
  if (!with_reg(r, 0x39, db, sb) || r->end - r->at < 2 || r->code[r->at++] != 0x72)
    return "a two-slice wide loop begins without its overlap check";
  const unsigned char ok_disp = r->code[r->at++];
  const int64_t ok_to = (int64_t)r->at + (int8_t)ok_disp;
  if (!with_rax(r, 0x89, db, true) || !with_rax(r, 0x29, sb, true) ||
      !same(r, cmp16, sizeof cmp16) || !leap(r, 2, &skip_overlap) ||
      ok_to != (int64_t)r->at)
    return "a two-slice wide loop has an invalid overlap check";
  if (!lea_next(r, counter) || !with_rax(r, 0x39, sl, true) ||
      !leap(r, 7, &skip_src) ||
      (!same_len && (!with_rax(r, 0x39, dl, true) || !leap(r, 7, &skip_dst))))
    return "a two-slice wide loop begins without its length checks";
  if (!constants(r))
    return "a constant of a wide loop is not one";
  for (unsigned k = 0; k < e->nsums; k++) {
    Vector *v = &r->x[LANES - 1 - k];
    if (!empty(v))
      return "a sum of a wide loop does not begin with 0";
    v->is = SUM;
    v->lasts = false;
  }
  const uint32_t again = r->at;
  const unsigned read = sixteen(r, 0x6f, sb, counter);
  if (read == LANES || r->x[read].is != UNKNOWN)
    return "a two-slice wide loop does not read its source";
  r->x[read].is = LANE;
  for (unsigned c = 0; c < CASES; c++)
    r->x[read].lane[c] = (unsigned char)c;
  const unsigned char step[] = {(unsigned char)(0x48 + counter / 8), 0x83,
                                (unsigned char)(0xc0 + counter % 8), LANES};
  unsigned char now[CASES];
  bool wrote = false;
  while (!same(r, step, sizeof step)) {
    const unsigned x = sixteen(r, 0x7f, db, counter);
    if (x == LANES) {
      if (!compute(r))
        return "a wide loop has an operation that it may not have";
    } else if (wrote || r->x[x].is != LANE)
      return "a two-slice wide loop writes what is not known";
    else {
      memcpy(now, r->x[x].lane, CASES);
      wrote = true;
    }
  }
  if (!wrote || memcmp(now, e->becomes, CASES))
    return "a two-slice wide loop writes other bytes";
  for (unsigned k = 0; k < e->nsums; k++)
    if (r->x[LANES - 1 - k].is != UNKNOWN ||
        memcmp(r->x[LANES - 1 - k].lane, e->grows[k], CASES))
      return "a wide loop adds something else";
  if (!lea_next(r, counter))
    return "a two-slice wide loop does not advance its counter";
  if (same_len) {
    if (!with_rax(r, 0x39, sl, true) || !leap(r, 6, &back) || back != again)
      return "a two-slice wide loop does not go on as it must";
  } else {
    if (!with_rax(r, 0x39, sl, true) || !leap(r, 7, &exit_src) ||
        !with_rax(r, 0x39, dl, true) || !leap(r, 6, &back) || back != again)
      return "a two-slice wide loop does not go on as it must";
  }
  const int64_t flush = r->at;
  if (!same_len && exit_src != flush)
    return "a two-slice wide loop skips flushing sums";
  for (unsigned k = 0; k < e->nsums; k++) {
    const unsigned char low = (unsigned char)(LANES - 1 - k - 8),
                        halves[] = {0x66, 0x41, 0x0f, 0x6f,
                                    (unsigned char)(0xc0 + low), 0x66, 0x0f,
                                    0x73, 0xd8, 8, 0x66, 0x41, 0x0f, 0xd4,
                                    (unsigned char)(0xc0 + low), 0x66, 0x48,
                                    0x0f, 0x7e, 0xc0};
    if (!same(r, halves, sizeof halves) || !with_rax(r, 0x01, sum[k], false))
      return "a wide loop leaves another sum";
  }
  return skip_large == r->at && skip_overlap == r->at && skip_src == r->at &&
                 (same_len || skip_dst == r->at)
             ? NULL
             : "a two-slice wide loop is not left where it ends";
}
bool wide_loop_two(Witness *w, const Widened *l, const Block *b) {
  Deed e;
  if (!deed_of_two(w, b->to, &e))
    return refuse(w, "a turn of a two-slice wide loop asks for more");
  const unsigned counter = register_of(w, b->to, e.counter);
  unsigned sum[SUMS] = {0};
  bool placed = counter != GENERAL;
  for (unsigned n = 0; n < e.nsums; n++) {
    sum[n] = register_of(w, b->to, e.sum[n]);
    placed = placed && sum[n] != GENERAL && sum[n] != counter &&
             sum[n] != l->base && sum[n] != l->length && sum[n] != l->dst_base &&
             sum[n] != l->dst_length;
  }
  const Term src_addr = known_part(w, e.src, 0),
             src_len = known_part(w, e.src, 1),
             dst_addr = known_part(w, e.dst, 0),
             dst_len = known_part(w, e.dst, 1);
  if (!placed || l->base == R_AX || l->length == R_AX ||
      l->dst_base == R_AX || l->dst_length == R_AX || l->base >= LANES ||
      l->length >= LANES || l->dst_base >= LANES || l->dst_length >= LANES ||
      counter == l->base || counter == l->length || counter == l->dst_base ||
      counter == l->dst_length || !src_addr || !src_len || !dst_addr ||
      !dst_len || w->reg[l->base] != src_addr ||
      w->reg[l->length] != src_len || w->reg[l->dst_base] != dst_addr ||
      w->reg[l->dst_length] != dst_len)
    return refuse(w, "a two-slice wide loop does not have what it needs");
  Reader r = {.code = w->c->code, .at = w->at, .end = w->end};
  const char *why = differs_two(&r, &e, l->base, l->length, l->dst_base,
                                l->dst_length, counter, sum);
  if (why)
    return refuse(w, why);
  w->at = r.at;
  w->reg[R_AX] = 0;
  w->flags.by = F_NONE;
  return true;
}
