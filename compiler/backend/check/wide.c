/* The first turns of a loop, made sixteen at a time by code before it. Nothing
   is known of how that code was found, and it has no fixed form between its
   first check and its last one. It is enough that a turn depends on one byte:
   the turn is followed in EryIR for each of the 256 values of it, the code is
   followed for the same 256, and what each puts there and adds has to be the
   same for every one. That is every case there is.

   Why the loop may go on from there. The code makes whole turns, none of which
   traps or leaves the loop, and changes only the bytes, the counter and the
   sums. So where it ends is a state in which the program comes to the head of
   the loop by itself, and whatever holds whenever it does holds here. The way
   to the head is therefore compared with what the registers were before the
   code, as if it was not there.

   Why none traps. The code is skipped unless the counter, the length and each
   sum are below 2^55, and a turn adds at most 255 to a sum. The counter only
   ever goes up to the length, and the bytes read and written are those from the
   counter on, sixteen more of which are below the length each time. */
#include "backend/check/witness.h"
#include <string.h>
enum { CASES = 256, LANES = 16, SUMS = 4, LONGEST = 128, HOPS = 40, NAMES = 16 };
/* What the program has in a register or a slot in the course of a turn: `n`,
   and with it what slot `from` had when the turn began, or the length. */
static const uint32_t ALONE = UINT32_MAX, LENGTH = UINT32_MAX - 1;
typedef struct {
  bool has;
  uint32_t from;
  uint64_t n;
} Content;
typedef struct {
  Witness *w;
  unsigned head;  /* its number in the program, as those of all blocks here */
  unsigned bytes; /* the storage, or ALONE before a turn names it */
  uint32_t counter;
  uint32_t slot[NAMES];
  Content in[NAMES], reg[LONGEST];
  unsigned of[LONGEST], nslots, nregs;
  unsigned now; /* the byte where the counter is */
  /* Whose value at the head any turn so far has added to. */
  uint32_t grown[NAMES];
  unsigned ngrown;
  uint32_t state_slot; /* live bool slot, or ALONE */
  unsigned state_in;   /* 0 or 1 when state_slot != ALONE */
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
  t->in[t->nslots] = slot == t->state_slot ? (Content){true, ALONE, t->state_in}
                                           : (Content){true, slot, 0};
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
/* The result of an operation on numbers, or none where it could trap. */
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
/* Whether an access is to the byte at the counter. */
static bool at_counter(const Turn *t, const Inst *i) {
  const Content k = content_of(t, i->arg[1]);
  return t->counter != ALONE && k.has && k.from == t->counter && !k.n &&
         i->arg[0] == t->bytes && !i->target;
}
/* Notes that a sum depends on what a slot had when the turn began. */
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
    if (i->target || (t->bytes != ALONE && t->bytes != i->arg[0]) ||
        !reference(t->w->p->ins[i->arg[0]].type) ||
        t->w->p->ins[i->arg[0]].elem != U8)
      return false;
    t->bytes = i->arg[0];
    r = (Content){true, LENGTH, 0};
    break;
  case INDEX:
    if (i->type != U8 || !at_counter(t, i))
      return false;
    r = (Content){true, ALONE, t->now};
    break;
  case SET:
    r = content_of(t, i->arg[2]);
    if (i->elem != U8 || !at_counter(t, i) || !r.has || r.from != ALONE ||
        r.n >= CASES)
      return false;
    t->now = (unsigned)r.n;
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
             (t->counter == ALONE || t->counter == x.from)) {
      t->counter = x.from; /* no turn is made that this does not hold in */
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
/* What a turn does with a byte: from the head of the loop until it is reached
   again. False if that asks for anything else or is not sure to happen. */
static bool turn(Turn *t, unsigned byte) {
  const IR *p = t->w->p;
  unsigned b = t->head;
  t->nregs = t->nslots = 0;
  t->now = byte;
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
      return true;
  }
  return false;
}
/* What the turns of the loop do, by byte. The sums are by increasing slot. */
typedef struct {
  unsigned char becomes[CASES], grows[SUMS][CASES], grows1[SUMS][CASES];
  unsigned char next_state[CASES];
  uint32_t sum[SUMS];
  uint32_t state;
  unsigned nsums;
  unsigned bytes;
  uint32_t counter;
  bool has_state;
} Deed;
/* A slot that the next turn finds as this one left it has to be the counter or
   a sum. Any other is not in its place at the head, so nobody asks for it. */
static bool counted(const Witness *w, unsigned head, uint32_t slot) {
  return expects(w, head - w->f->block, w->slot[slot - w->f->slot]);
}
static bool deed_of(Witness *w, unsigned head, Deed *e) {
  Turn t = {.w = w,
            .head = head,
            .bytes = ALONE,
            .counter = ALONE,
            .state_slot = ALONE};
  *e = (Deed){.nsums = 0};
  /* First which slots there are, and then what each byte does to them. */
  for (unsigned round = 0; round < 2; round++)
    for (unsigned byte = 0; byte < CASES; byte++) {
      if (!turn(&t, byte) || t.counter == ALONE || t.bytes == ALONE)
        return false;
      e->becomes[byte] = (unsigned char)t.now;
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
        memset(e->grows, 0, sizeof e->grows); /* the second round has them */
      }
    }
  /* The code looks at how large the counter and the sums are and at nothing
     else, so a sum with any other slot could trap where the code goes on. */
  for (unsigned k = 0; k < t.ngrown; k++) {
    unsigned at = 0;
    while (at < e->nsums && e->sum[at] != t.grown[k])
      at++;
    if (t.grown[k] != t.counter && at == e->nsums)
      return false;
  }
  e->bytes = t.bytes;
  e->counter = t.counter;
  return true;
}
/* Independent 512-case evaluator for loops carrying one live bool slot whose
   next value depends only on the current byte. */
static bool deed_of_state(Witness *w, unsigned head, uint32_t state_slot,
                          Deed *e) {
  Turn t = {.w = w,
            .head = head,
            .bytes = ALONE,
            .counter = ALONE,
            .state_slot = state_slot};
  *e = (Deed){.state = state_slot, .has_state = true};
  for (unsigned round = 0; round < 2; round++) {
    for (unsigned prev = 0; prev < 2; prev++) {
      t.state_in = prev;
      for (unsigned byte = 0; byte < CASES; byte++) {
        if (!turn(&t, byte) || t.counter == ALONE || t.bytes == ALONE)
          return false;
        if (!prev)
          e->becomes[byte] = (unsigned char)t.now;
        else if (e->becomes[byte] != (unsigned char)t.now)
          return false;
        if (slot_of(&t, t.counter)->from != t.counter ||
            slot_of(&t, t.counter)->n != 1)
          return false;
        bool saw_state = false;
        for (unsigned k = 0; k < t.nslots; k++) {
          const uint32_t slot = t.slot[k];
          if (slot == state_slot) {
            if (t.in[k].from != ALONE || t.in[k].n > 1)
              return false;
            if (!prev)
              e->next_state[byte] = (unsigned char)t.in[k].n;
            else if (e->next_state[byte] != (unsigned char)t.in[k].n)
              return false;
            saw_state = true;
            continue;
          }
          if (slot == t.counter || !counted(w, head, slot) ||
              (t.in[k].from == slot && !t.in[k].n))
            continue;
          if (t.in[k].from != slot)
            return false;
          unsigned at = 0;
          while (at < e->nsums && e->sum[at] < slot)
            at++;
          if (at < e->nsums && e->sum[at] == slot) {
            if (round) {
              if (!prev)
                e->grows[at][byte] = (unsigned char)t.in[k].n;
              else
                e->grows1[at][byte] = (unsigned char)t.in[k].n;
            }
            continue;
          }
          if (e->nsums == SUMS - 1)
            return false;
          for (unsigned m = e->nsums++; m > at; m--)
            e->sum[m] = e->sum[m - 1];
          e->sum[at] = slot;
        }
        if (!saw_state)
          return false;
      }
    }
  }
  for (unsigned k = 0; k < t.ngrown; k++) {
    unsigned at = 0;
    while (at < e->nsums && e->sum[at] != t.grown[k])
      at++;
    if (t.grown[k] != t.counter && at == e->nsums)
      return false;
  }
  bool zero = false, one = false;
  for (unsigned c = 0; c < CASES; c++) {
    zero |= !e->next_state[c];
    one |= e->next_state[c];
  }
  if (!zero || !one)
    return false;
  e->bytes = t.bytes;
  e->counter = t.counter;
  return true;
}
/* What a register of vectors has in each lane, if the byte there was one of the
   256 when the code read it. Of TOTAL, for each half what its eight lanes have
   together. CARRY is the state before the round, NEXT_CARRY the one after it. */
typedef struct {
  enum { UNKNOWN, LANE, STATE_LANE, CARRY, NEXT_CARRY, SHIFTED, TOTAL, SUM } is;
  bool lasts;   /* made before the first turn, and the same in all */
  bool is_next; /* equals the expected next_state mask for all 256 bytes */
  unsigned char lane[CASES], lane1[CASES];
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
/* A jump over 32 bits of distance, and where it goes. */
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
/* op rax, reg or op reg, rax. */
static bool with_rax(Reader *r, unsigned op, unsigned reg, bool into_rax) {
  const unsigned high = reg / 8, low = reg % 8;
  const unsigned char want[] = {
      (unsigned char)(0x48 + (into_rax ? 4 * high : high)), (unsigned char)op,
      (unsigned char)(0xc0 + (into_rax ? 8 * low : low))};
  return same(r, want, sizeof want);
}
/* rax = counter + 16, compared with the length. */
static bool ahead(Reader *r, unsigned counter, unsigned length) {
  const unsigned char lea[] = {(unsigned char)(0x48 + counter / 8), 0x8d,
                               (unsigned char)(0x40 + counter % 8)},
                      sib = 0x24, by = LANES;
  return same(r, lea, sizeof lea) &&
         (counter % 8 != R_SP || same(r, &sib, 1)) && same(r, &by, 1) &&
         with_rax(r, 0x39, length, true);
}
/* The sixteen bytes from the counter on, `op` 6f into a register of vectors and
   7f out of it, whose number this gives, or LANES. */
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
/* 66, 0f, an operation and two registers. */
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
/* The constants, each of which stays what it is. */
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
/* One operation on vectors, for all bytes at once. */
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
  if (op == 0xd4) { /* each sum gets one thing in a turn */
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
/* The register that a slot is in at the head of the loop, or GENERAL. */
static unsigned register_of(const Witness *w, unsigned head, uint32_t slot) {
  const uint32_t v = w->slot[slot - w->f->slot], place = w->c->place[v];
  return counted(w, head, slot) && place > PLACE_REG &&
                 place < PLACE_REG + LANES
             ? place - PLACE_REG
             : GENERAL;
}
/* The code, against what a turn does. Gives why it is not that, or NULL. */
static const char *differs(Reader *r, const Deed *e, unsigned base,
                           unsigned length, unsigned counter,
                           const unsigned sum[SUMS]) {
  static const unsigned char large[] = {0x48, 0xc1, 0xe8, 55};
  int64_t skip[2], back;
  /* Not a turn unless all of them are below 2^55. */
  bool ok = with_rax(r, 0x89, length, true) && with_rax(r, 0x09, counter, true);
  for (unsigned k = 0; k < e->nsums; k++)
    ok = ok && with_rax(r, 0x09, sum[k], true);
  if (!ok || !same(r, large, sizeof large) || !leap(r, 5, &skip[0]) ||
      !ahead(r, counter, length) || !leap(r, 7, &skip[1]))
    return "a wide loop begins without its checks";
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
  const unsigned read = sixteen(r, 0x6f, base, counter);
  if (read == LANES || r->x[read].is != UNKNOWN)
    return "a wide loop does not read its bytes";
  r->x[read].is = LANE;
  for (unsigned c = 0; c < CASES; c++)
    r->x[read].lane[c] = (unsigned char)c;
  const unsigned char step[] = {(unsigned char)(0x48 + counter / 8), 0x83,
                                (unsigned char)(0xc0 + counter % 8), LANES};
  unsigned char now[CASES];
  bool wrote = false;
  memcpy(now, r->x[read].lane, CASES);
  while (!same(r, step, sizeof step)) {
    const unsigned x = sixteen(r, 0x7f, base, counter);
    if (x == LANES) {
      if (!compute(r))
        return "a wide loop has an operation that it may not have";
    } else if (wrote || r->x[x].is != LANE)
      return "a wide loop writes what is not known";
    else {
      memcpy(now, r->x[x].lane, CASES);
      wrote = true;
    }
  }
  if (memcmp(now, e->becomes, CASES))
    return "a wide loop writes other bytes";
  for (unsigned k = 0; k < e->nsums; k++)
    if (r->x[LANES - 1 - k].is != UNKNOWN ||
        memcmp(r->x[LANES - 1 - k].lane, e->grows[k], CASES))
      return "a wide loop adds something else";
  if (!ahead(r, counter, length) || !leap(r, 6, &back) || back != again)
    return "a wide loop does not go on as it must";
  for (unsigned k = 0; k < e->nsums; k++) {
    /* movdqa xmm0, x; psrldq xmm0, 8; paddq xmm0, x; movq rax, xmm0 */
    const unsigned char low = (unsigned char)(LANES - 1 - k - 8),
                        halves[] = {0x66, 0x41, 0x0f, 0x6f,
                                    (unsigned char)(0xc0 + low), 0x66, 0x0f,
                                    0x73, 0xd8, 8, 0x66, 0x41, 0x0f, 0xd4,
                                    (unsigned char)(0xc0 + low), 0x66, 0x48,
                                    0x0f, 0x7e, 0xc0};
    if (!same(r, halves, sizeof halves) || !with_rax(r, 0x01, sum[k], false))
      return "a wide loop leaves another sum";
  }
  return skip[0] == r->at && skip[1] == r->at
             ? NULL
             : "a wide loop is not left where it ends";
}
static bool matches_next(const unsigned char lane[CASES], const Deed *e,
                         bool invert) {
  for (unsigned c = 0; c < CASES; c++)
    if (lane[c] != (invert ? (e->next_state[c] ? 0 : 0xff)
                           : (e->next_state[c] ? 0xff : 0)))
      return false;
  return true;
}
static bool shift_vector(Reader *r, unsigned *dir, unsigned *x,
                         unsigned *count) {
  uint32_t at = r->at;
  unsigned rex = 0;
  if (r->end - at < 6 || r->code[at++] != 0x66)
    return false;
  if ((r->code[at] & 0xf0) == 0x40)
    rex = r->code[at++];
  if ((rex & 0xfe) && (rex & 0xfe) != 0x40)
    return false;
  if (r->end - at < 4 || r->code[at] != 0x0f || r->code[at + 1] != 0x73)
    return false;
  const unsigned modrm = r->code[at + 2], reg = modrm >> 3 & 7;
  if (modrm < 0xc0 || (reg != 3 && reg != 7))
    return false;
  *dir = reg;
  *x = (modrm & 7) + (rex & 1 ? 8 : 0);
  *count = r->code[at + 3];
  r->at = at + 4;
  return true;
}
static bool byte_op(unsigned op, unsigned x, unsigned y, unsigned *v) {
  switch (op) {
  case 0x74:
    *v = x == y ? 0xff : 0;
    return true;
  case 0xda:
    *v = x < y ? x : y;
    return true;
  case 0xde:
    *v = x > y ? x : y;
    return true;
  case 0xdb:
    *v = x & y;
    return true;
  case 0xdf:
    *v = ~x & y;
    return true;
  case 0xeb:
    *v = x | y;
    return true;
  case 0xf8:
    *v = x - y;
    return true;
  case 0xfc:
    *v = x + y;
    return true;
  default:
    return false;
  }
}
static bool compute_state(Reader *r, const Deed *e, bool invert) {
  const uint32_t start = r->at;
  unsigned dir, x, count;
  if (shift_vector(r, &dir, &x, &count)) {
    Vector *v = &r->x[x];
    if (v->lasts || v->is != LANE || !v->is_next)
      return false;
    if (dir == 7 && count == 1) {
      v->is = SHIFTED;
      v->is_next = false;
      return true;
    }
    if (dir == 3 && count == 15) {
      v->is = NEXT_CARRY;
      v->is_next = false;
      return true;
    }
    return false;
  }
  r->at = start;
  unsigned op, a, b;
  if (!two_vectors(r, &op, &a, &b))
    return false;
  Vector *to = &r->x[a];
  const Vector *from = &r->x[b];
  if (to->lasts)
    return false;
  if (op == 0x6f) {
    if (from->is != LANE && from->is != STATE_LANE)
      return false;
    memcpy(to->lane, from->lane, CASES);
    memcpy(to->lane1, from->lane1, CASES);
    to->is = from->is;
    to->is_next = from->is_next;
    return true;
  }
  if (op == 0xd4) {
    if (to->is != SUM || from->is != TOTAL)
      return false;
    memcpy(to->lane, from->lane, CASES);
    memcpy(to->lane1, from->lane1, CASES);
    to->is = UNKNOWN;
    return true;
  }
  if (op == 0xeb && to->is == SHIFTED && from->is == CARRY) {
    to->is = STATE_LANE;
    to->is_next = false;
    memset(to->lane, 0, CASES);
    memset(to->lane1, 0xff, CASES);
    return true;
  }
  const bool to_ok = to->is == LANE || to->is == STATE_LANE,
             from_ok = from->is == LANE || from->is == STATE_LANE;
  if (!to_ok || !from_ok)
    return false;
  if (op == 0xf6) {
    if (!empty(from))
      return false;
    if (to->is == LANE)
      memcpy(to->lane1, to->lane, CASES);
    to->is = TOTAL;
    to->is_next = false;
    return true;
  }
  const bool mixed = to->is == STATE_LANE || from->is == STATE_LANE;
  for (unsigned c = 0; c < CASES; c++) {
    unsigned v0 = 0, v1 = 0;
    if (!byte_op(op, to->lane[c], from->lane[c], &v0))
      return false;
    if (mixed) {
      const unsigned t1 = to->is == STATE_LANE ? to->lane1[c] : to->lane[c];
      const unsigned f1 = from->is == STATE_LANE ? from->lane1[c] : from->lane[c];
      byte_op(op, t1, f1, &v1);
      to->lane1[c] = (unsigned char)v1;
    }
    to->lane[c] = (unsigned char)v0;
  }
  to->is = mixed ? STATE_LANE : LANE;
  to->is_next = !mixed && matches_next(to->lane, e, invert);
  return true;
}
static const char *differs_state(Reader *r, const Deed *e, unsigned base,
                                 unsigned length, unsigned counter,
                                 unsigned state_reg, const unsigned sum[SUMS]) {
  static const unsigned char large[] = {0x48, 0xc1, 0xe8, 55};
  static const unsigned char xor1[] = {0x83, 0xf0, 1};
  static const unsigned char init_carry[] = {0xf7, 0xd8, 0x0f, 0xb6, 0xc0,
                                             0x66, 0x44, 0x0f, 0x6e, 0xe0};
  static const unsigned char read_carry[] = {0x66, 0x44, 0x0f, 0x7e, 0xe0,
                                             0x83, 0xe0, 1};
  int64_t skip[2], back;
  bool ok = with_rax(r, 0x89, length, true) && with_rax(r, 0x09, counter, true);
  for (unsigned k = 0; k < e->nsums; k++)
    ok = ok && with_rax(r, 0x09, sum[k], true);
  if (!ok || !same(r, large, sizeof large) || !leap(r, 5, &skip[0]) ||
      !ahead(r, counter, length) || !leap(r, 7, &skip[1]))
    return "a wide loop begins without its checks";
  if (!constants(r))
    return "a constant of a wide loop is not one";
  for (unsigned k = 0; k < e->nsums; k++) {
    Vector *v = &r->x[LANES - 1 - k];
    if (!empty(v))
      return "a sum of a wide loop does not begin with 0";
    v->is = SUM;
    v->lasts = false;
  }
  if (!with_rax(r, 0x89, state_reg, true))
    return "a stateful wide loop does not load its state";
  const bool invert = same(r, xor1, sizeof xor1);
  if (!same(r, init_carry, sizeof init_carry))
    return "a stateful wide loop does not set its carry";
  if (r->x[12].is != UNKNOWN)
    return "a stateful wide loop overwrites a constant with its carry";
  r->x[12] = (Vector){.is = CARRY};
  const uint32_t again = r->at;
  const unsigned read = sixteen(r, 0x6f, base, counter);
  if (read == LANES || r->x[read].is != UNKNOWN)
    return "a wide loop does not read its bytes";
  r->x[read].is = LANE;
  for (unsigned c = 0; c < CASES; c++)
    r->x[read].lane[c] = (unsigned char)c;
  r->x[read].is_next = matches_next(r->x[read].lane, e, invert);
  const unsigned char step[] = {(unsigned char)(0x48 + counter / 8), 0x83,
                                (unsigned char)(0xc0 + counter % 8), LANES};
  unsigned char now[CASES];
  bool wrote = false;
  memcpy(now, r->x[read].lane, CASES);
  while (!same(r, step, sizeof step)) {
    const unsigned x = sixteen(r, 0x7f, base, counter);
    if (x == LANES) {
      if (!compute_state(r, e, invert))
        return "a wide loop has an operation that it may not have";
    } else if (wrote || r->x[x].is != LANE)
      return "a wide loop writes what is not known";
    else {
      memcpy(now, r->x[x].lane, CASES);
      wrote = true;
    }
  }
  if (r->x[12].is != NEXT_CARRY)
    return "a stateful wide loop does not update its carry";
  if (memcmp(now, e->becomes, CASES))
    return "a wide loop writes other bytes";
  for (unsigned k = 0; k < e->nsums; k++) {
    const Vector *v = &r->x[LANES - 1 - k];
    const unsigned char *want0 = invert ? e->grows1[k] : e->grows[k];
    const unsigned char *want1 = invert ? e->grows[k] : e->grows1[k];
    if (v->is != UNKNOWN || memcmp(v->lane, want0, CASES) ||
        memcmp(v->lane1, want1, CASES))
      return "a wide loop adds something else";
  }
  if (!ahead(r, counter, length) || !leap(r, 6, &back) || back != again)
    return "a wide loop does not go on as it must";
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
  if (!same(r, read_carry, sizeof read_carry) ||
      (invert && !same(r, xor1, sizeof xor1)) ||
      !with_rax(r, 0x89, state_reg, false))
    return "a stateful wide loop does not store its state";
  return skip[0] == r->at && skip[1] == r->at
             ? NULL
             : "a wide loop is not left where it ends";
}
bool wide_loop_at(const Witness *w, uint32_t at) {
  for (uint32_t k = 0; k < w->c->nwidened; k++)
    if (w->c->widened[k].at == at)
      return true;
  return false;
}
bool wide_loop(Witness *w, uint32_t block) {
  const Claim *c = w->c;
  const Block *b = &w->p->blocks[w->f->block + block];
  for (uint32_t k = 0; k < c->nwidened; k++) {
    const Widened *l = &c->widened[k];
    if (l->before >= c->blocks)
      return refuse(w, "a wide loop is claimed of no block");
    if (l->before != block)
      continue;
    if (next_event(w).kind != E_WIDE || w->at != l->at)
      return refuse(w, "a wide loop is not where it is claimed");
    if (w->arm64 || b->term != JUMP || b->to == w->f->block)
      return refuse(w, "a wide loop is claimed of what is no loop");
    /* What else a register has to hold at the head would not be kept up. */
    const uint32_t head = b->to - w->f->block;
    for (uint32_t n = 0; n < c->nlasting; n++)
      if (c->lasting[n].first <= head && c->lasting[n].last >= head)
        return refuse(w, "a wide loop keeps an element");
    for (uint32_t n = 0; n < c->nfacts; n++)
      if (c->facts[n].block == head && c->facts[n].kind == FACT_DONE)
        return refuse(w, "a wide loop keeps a division");
    if (l->dst_base || l->dst_length) {
      if (!wide_loop_two(w, l, b))
        return false;
      continue;
    }
    Deed e;
    bool found = deed_of(w, b->to, &e);
    if (!found) {
      for (uint32_t s = w->f->slot; s < w->f->slot_end && !found; s++) {
        if (w->p->slots[s] == BOOL && counted(w, b->to, s))
          found = deed_of_state(w, b->to, s, &e);
      }
    }
    if (!found)
      return refuse(w, "a turn of a wide loop asks for more than a byte");
    const unsigned counter = register_of(w, b->to, e.counter);
    unsigned sum[SUMS] = {0}, state_reg = GENERAL;
    bool placed = counter != GENERAL;
    for (unsigned n = 0; n < e.nsums; n++) {
      sum[n] = register_of(w, b->to, e.sum[n]);
      placed = placed && sum[n] != GENERAL;
    }
    if (e.has_state) {
      state_reg = register_of(w, b->to, e.state);
      placed = placed && state_reg != GENERAL && state_reg != counter &&
               state_reg != l->base && state_reg != l->length;
    }
    const Term address = known_part(w, e.bytes, 0),
               length = known_part(w, e.bytes, 1);
    if (!placed || l->base == R_AX || l->length == R_AX || l->base >= LANES ||
        l->length >= LANES || !address || !length ||
        w->reg[l->base] != address || w->reg[l->length] != length)
      return refuse(w, "a wide loop does not have what it needs");
    Reader r = {.code = w->c->code, .at = w->at, .end = w->end};
    const char *why =
        e.has_state ? differs_state(&r, &e, l->base, l->length, counter,
                                    state_reg, sum)
                    : differs(&r, &e, l->base, l->length, counter, sum);
    if (why)
      return refuse(w, why);
    w->at = r.at;
    /* The way to the head is shown next, and nothing there may count on what
       the code used. */
    w->reg[R_AX] = 0;
    w->flags.by = F_NONE;
  }
  return true;
}
