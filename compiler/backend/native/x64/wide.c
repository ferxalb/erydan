/* Loops over bytes that go sixteen at a time. In such a loop a turn takes one
   byte of a slice, may put another one there, and adds to sums, and all of that
   follows from the byte alone. So the turn is worked out for each of the 256
   bytes there are, and the code is made from these tables and not from the way
   in which the program says it: a table is a number or the byte itself, and
   something more in a few ranges of bytes.

   The code stands at the end of the block before the loop, does as many whole
   sixteens as there are and leaves the counter and the sums as those turns
   would have. The loop follows as it is and does the rest, so it also has every
   trap. That none comes earlier is certain, since nothing begins unless the
   length, the counter and each sum are below 2^55: a sum grows by at most 255
   in each turn. */
#include "backend/native/x64/build.h"
#include <string.h>
enum { EVERY = 256, TURN = 96, PIECES = 8, STEPS = 32, NAMED = 16 };
/* What a register of a turn is: a number, a slot as the turn found it and `n`
   more, or the length of the storage. */
typedef struct {
  enum { NOTHING, NUMERAL, OF_SLOT, OF_LENGTH } kind;
  uint32_t of; /* the slot, counted from the first */
  uint64_t n;
} Known;
typedef struct {
  const Work *w;
  const Block *block; /* the first of the function */
  uint32_t head;
  unsigned first, end; /* the instructions of the loop */
  unsigned storage;    /* the register of the slice, or NOWHERE */
  uint32_t counter;    /* a slot, or NOWHERE */
  uint32_t state_slot; /* a live bool slot, or NOWHERE */
  unsigned state_in;   /* 0 or 1 when evaluating with state_slot */
  Known made[TURN], slot[NAMED];
  uint32_t name[NAMED], named; /* the slots of the loop, as `slot` has them */
  bool raised[NAMED]; /* of which a turn has a sum with more than 0 */
  uint64_t byte; /* what the element is now */
} Trial;
static bool settle_step(const Inst *i, uint64_t x, uint64_t y, uint64_t *v) {
  /* For numbers without sign, and only where nothing can trap. */
  const uint64_t most = type_mask(i->type);
  switch (i->op) {
  case ADD:
    *v = x + y;
    return *v >= x && *v <= most;
  case SUB:
    *v = x - y;
    return x >= y;
  case MUL:
    *v = x * y;
    return (!x || *v / x == y) && *v <= most;
  case DIV:
    *v = y ? x / y : 0;
    return y;
  case REM:
    *v = y ? x % y : 0;
    return y;
  case EQ:
    *v = x == y;
    return true;
  case NE:
    *v = x != y;
    return true;
  case LT:
    *v = x < y;
    return true;
  case LE:
    *v = x <= y;
    return true;
  case GT:
    *v = x > y;
    return true;
  case GE:
    *v = x >= y;
    return true;
  case BAND:
    *v = x & y;
    return true;
  case BOR:
    *v = x | y;
    return true;
  case BXOR:
    *v = x ^ y;
    return true;
  case SHR:
    *v = y < 64 ? x >> y : 0;
    return y < 8 * type_bytes(i->type);
  case SHL:
    *v = y < 64 ? x << y : 0;
    return y < 8 * type_bytes(i->type) && *v <= most && *v >> y == x;
  case WADD:
    *v = (x + y) & most;
    return true;
  case WSUB:
    *v = (x - y) & most;
    return true;
  case WMUL:
    *v = (x * y) & most;
    return true;
  default:
    return false;
  }
}
static bool unsigned_number(unsigned type) {
  return type == BOOL || (is_integer(type) && !is_signed(type));
}
static Known known_as(const Trial *t, unsigned reg) {
  /* What else is a number, as the length of an array of the frame, the witness
     does not take for one here. */
  const Inst *i = &t->w->p->ins[reg];
  if (i->op == CONSTANT)
    return (Known){.kind = NUMERAL, .n = i->value};
  return reg >= t->first && reg < t->end ? t->made[reg - t->first]
                                         : (Known){.kind = NOTHING};
}
/* Whether a register is the counter as the turn found it, and the storage the
   one that this loop reaches. */
static bool element(Trial *t, const Inst *i) {
  const Known at = known_as(t, i->arg[1]);
  if (at.kind != OF_SLOT || at.n || at.of != t->counter || i->target ||
      i->arg[0] != t->storage)
    return false;
  return true;
}
/* What a slot of the loop has. NULL for one more than there is room for. */
static Known *slot_at(Trial *t, const Inst *i) {
  const uint32_t name = (uint32_t)i->target - t->w->f->slot;
  uint32_t k = 0;
  while (k < t->named && t->name[k] != name)
    k++;
  if (k == NAMED)
    return NULL;
  if (k == t->named) {
    t->name[t->named++] = name;
    t->slot[k] = name == t->state_slot
                     ? (Known){.kind = NUMERAL, .n = t->state_in}
                     : (Known){.kind = OF_SLOT, .of = name};
  }
  return &t->slot[k];
}
/* One instruction of the turn. False if it asks for more than the byte. */
static bool try_step(Trial *t, unsigned at) {
  const Inst *i = &t->w->p->ins[at];
  Known *to = &t->made[at - t->first], a = {0}, b = {0};
  if (i->op == CONSTANT)
    return unsigned_number(i->type);
  if (i->op == LOAD || i->op == STORE) {
    Known *s = slot_at(t, i);
    if (!s || !is_primitive(i->op == LOAD ? i->type : i->elem))
      return false;
    if (i->op == LOAD)
      *to = *s;
    else
      *s = known_as(t, i->arg[0]);
    return s->kind == NUMERAL || s->kind == OF_SLOT;
  }
  if (i->op == LEN) {
    const Inst *of = &t->w->p->ins[i->arg[0]];
    if (i->target || i->arg[0] >= t->first || !reference(of->type) ||
        of->elem != U8 || frame_array(of) ||
        (t->storage != NOWHERE && t->storage != i->arg[0]))
      return false;
    t->storage = i->arg[0];
    to->kind = OF_LENGTH;
    return true;
  }
  if (i->op == INDEX) {
    *to = (Known){.kind = NUMERAL, .n = t->byte};
    return i->type == U8 && element(t, i);
  }
  if (i->op == SET) {
    const Known v = known_as(t, i->arg[2]);
    t->byte = v.n;
    return i->elem == U8 && v.kind == NUMERAL && element(t, i);
  }
  if (!plain(i->op) || !i->n || i->n > 2 || !unsigned_number(i->type))
    return false;
  a = known_as(t, i->arg[0]);
  if (i->n == 2)
    b = known_as(t, i->arg[1]);
  if (i->op == LT && a.kind == OF_SLOT && !a.n && b.kind == OF_LENGTH) {
    if (t->counter != NOWHERE && t->counter != a.of)
      return false;
    t->counter = a.of;
    *to = (Known){.kind = NUMERAL, .n = 1};
    return true;
  }
  if (i->op == ADD && i->type == U64 && b.kind == OF_SLOT) {
    const Known other = a;
    a = b;
    b = other;
  }
  if (i->op == ADD && i->type == U64 && a.kind == OF_SLOT) {
    for (uint32_t k = 0; k < t->named; k++)
      t->raised[k] |= t->name[k] == a.of && b.n;
    *to = (Known){.kind = OF_SLOT, .of = a.of, .n = a.n + b.n};
    return b.kind == NUMERAL && b.n < EVERY && to->n < EVERY;
  }
  if (a.kind != NUMERAL || (i->n == 2 && b.kind != NUMERAL) ||
      (i->elem && !unsigned_number(i->elem)))
    return false;
  to->kind = NUMERAL;
  if (i->op == NOT)
    to->n = !a.n;
  else if (i->op == BNOT)
    to->n = ~a.n & type_mask(i->type);
  else if (i->op == CAST)
    to->n = a.n;
  else
    return i->n == 2 && settle_step(i, a.n, b.n, &to->n);
  return to->n <= type_mask(i->type);
}
/* One turn with one byte, from the head of the loop until it is there again. */
static bool try_turn(Trial *t, unsigned byte) {
  const Work *w = t->w;
  for (uint32_t k = 0; k < t->named; k++)
    t->slot[k] = t->name[k] == t->state_slot
                     ? (Known){.kind = NUMERAL, .n = t->state_in}
                     : (Known){.kind = OF_SLOT, .of = t->name[k]};
  t->byte = byte;
  uint32_t b = t->head;
  for (unsigned n = 0; n < STEPS; n++) {
    const Block *block = &t->block[b];
    if (block->first < t->first || block->end > t->end)
      return false;
    for (unsigned at = block->first; at < block->end; at++)
      if (!try_step(t, at))
        return false;
    if (block->term == RETURN)
      return false;
    uint32_t to = block->to;
    if (block->term == BRANCH) {
      const Known v = known_as(t, block->value);
      if (v.kind != NUMERAL)
        return false;
      to = v.n ? block->to : block->other;
    }
    b = to - w->f->block;
    if (b == t->head)
      return true;
    if (b < t->head)
      return false;
  }
  return false;
}
/* What the loop does with each byte (and optional 1-bit state). */
typedef struct {
  unsigned char byte[EVERY];
  unsigned char more[WIDE_SUMS][EVERY];
  unsigned char more1[WIDE_SUMS][EVERY]; /* when has_state and prev == 1 */
  unsigned char next_state[EVERY];       /* 0 or 1, pure function of byte */
  uint32_t sum[WIDE_SUMS];               /* slots */
  uint32_t state;                        /* bool slot if has_state */
  unsigned nsums;
  bool has_state;
} Turns;
/* Whether a slot has something that the next turn could read. */
static bool wanted(const Work *w, uint32_t head, uint32_t slot) {
  const uint32_t d = w->dense[w->slot_base[slot]];
  return d != NOWHERE &&
         w->live[(size_t)head * w->words + d / 64] >> (d % 64) & 1;
}
static void sort_sums(Turns *of) {
  /* The witness counts them from the first slot on. */
  for (unsigned a = 1; a < of->nsums; a++)
    for (unsigned b = a; b && of->sum[b] < of->sum[b - 1]; b--) {
      unsigned char tmp[EVERY];
      const uint32_t s = of->sum[b];
      of->sum[b] = of->sum[b - 1];
      of->sum[b - 1] = s;
      memcpy(tmp, of->more[b], EVERY);
      memcpy(of->more[b], of->more[b - 1], EVERY);
      memcpy(of->more[b - 1], tmp, EVERY);
      if (of->has_state) {
        memcpy(tmp, of->more1[b], EVERY);
        memcpy(of->more1[b], of->more1[b - 1], EVERY);
        memcpy(of->more1[b - 1], tmp, EVERY);
      }
    }
}
static bool all_turns(Trial *t, Turns *of) {
  const Work *w = t->w;
  for (unsigned byte = 0; byte < EVERY; byte++) {
    if (!try_turn(t, byte) || t->counter == NOWHERE)
      return false;
    of->byte[byte] = (unsigned char)t->byte;
    for (uint32_t s = 0; s < t->named; s++) {
      const Known *k = &t->slot[s];
      const uint32_t name = t->name[s];
      const bool same = k->kind == OF_SLOT && k->of == name;
      if (name == t->counter) {
        if (!same || k->n != 1)
          return false;
        continue;
      }
      if ((same && !k->n) || !wanted(w, t->head, name))
        continue; /* each turn begins by giving it a value */
      unsigned at = 0;
      while (at < of->nsums && of->sum[at] != name)
        at++;
      if (!same || at == WIDE_SUMS)
        return false;
      if (at == of->nsums)
        of->sum[of->nsums++] = name;
      of->more[at][byte] = (unsigned char)k->n;
    }
  }
  /* A sum traps by what the slot has when the turn begins, also where only the
     turn uses it. The code looks at the counter and the sums, so no other slot
     may be in one. */
  for (uint32_t s = 0; s < t->named; s++) {
    unsigned at = 0;
    while (at < of->nsums && of->sum[at] != t->name[s])
      at++;
    if (t->raised[s] && t->name[s] != t->counter && at == of->nsums)
      return false;
  }
  sort_sums(of);
  return true;
}
/* Evaluate a loop that carries one live bool slot whose next value depends
   only on the current byte (such as words.ery). */
static bool all_turns_state(Trial *t, uint32_t state_slot, Turns *of) {
  const Work *w = t->w;
  *of = (Turns){.state = state_slot, .has_state = true};
  t->state_slot = state_slot;
  for (unsigned prev = 0; prev < 2; prev++) {
    t->state_in = prev;
    for (unsigned byte = 0; byte < EVERY; byte++) {
      if (!try_turn(t, byte) || t->counter == NOWHERE)
        return false;
      if (!prev)
        of->byte[byte] = (unsigned char)t->byte;
      else if (of->byte[byte] != (unsigned char)t->byte)
        return false;
      bool saw_state = false;
      for (uint32_t s = 0; s < t->named; s++) {
        const Known *k = &t->slot[s];
        const uint32_t name = t->name[s];
        if (name == state_slot) {
          if (k->kind != NUMERAL || k->n > 1)
            return false;
          if (!prev)
            of->next_state[byte] = (unsigned char)k->n;
          else if (of->next_state[byte] != (unsigned char)k->n)
            return false;
          saw_state = true;
          continue;
        }
        const bool same = k->kind == OF_SLOT && k->of == name;
        if (name == t->counter) {
          if (!same || k->n != 1)
            return false;
          continue;
        }
        if ((same && !k->n) || !wanted(w, t->head, name))
          continue;
        unsigned at = 0;
        while (at < of->nsums && of->sum[at] != name)
          at++;
        if (!same || at == WIDE_SUMS - 1)
          return false;
        if (at == of->nsums)
          of->sum[of->nsums++] = name;
        if (!prev)
          of->more[at][byte] = (unsigned char)k->n;
        else
          of->more1[at][byte] = (unsigned char)k->n;
      }
      if (!saw_state)
        return false;
    }
  }
  for (uint32_t s = 0; s < t->named; s++) {
    unsigned at = 0;
    while (at < of->nsums && of->sum[at] != t->name[s])
      at++;
    if (t->raised[s] && t->name[s] != t->counter && at == of->nsums)
      return false;
  }
  bool zero = false, one = false;
  for (unsigned c = 0; c < EVERY; c++) {
    zero |= !of->next_state[c];
    one |= of->next_state[c];
  }
  if (!zero || !one)
    return false;
  sort_sums(of);
  return true;
}
/* A table as the byte or nothing, and something else in a few ranges of bytes:
   a constant, the byte plus `is` modulo 256, or `is` minus the byte. */
enum { PIECE_CONST, PIECE_ADD, PIECE_SUB };
typedef struct {
  bool itself;
  unsigned n;
  struct {
    unsigned char low, high, is, kind;
  } piece[PIECES];
} Ranges;
/* The first byte from `c` on that leaves a run of slope 0 (constant), 1 (c + k)
   or 2 (k - c). */
static unsigned run_of(const unsigned char *table, unsigned c, unsigned slope) {
  unsigned to = c;
  while (++to < EVERY) {
    const unsigned char d = (unsigned char)(table[to] - table[c]);
    const unsigned char want = slope == 0   ? 0
                               : slope == 1 ? (unsigned char)(to - c)
                                            : (unsigned char)(c - to);
    if (d != want)
      break;
  }
  return to;
}
static bool ranges_from(const unsigned char *table, bool itself, Ranges *r) {
  *r = (Ranges){.itself = itself};
  for (unsigned c = 0; c < EVERY;) {
    const unsigned equal = run_of(table, c, 0), up = run_of(table, c, 1),
                   down = run_of(table, c, 2);
    unsigned kind = PIECE_CONST, to = equal;
    if ((up - c >= (itself ? 2u : 3u) && up > to) ||
        (itself && table[c] == c && up >= to)) {
      kind = PIECE_ADD;
      to = up;
    }
    if (down - c >= 3 && down > to) {
      kind = PIECE_SUB;
      to = down;
    }
    const unsigned char is =
        kind == PIECE_CONST ? table[c]
        : kind == PIECE_ADD ? (unsigned char)(table[c] - c)
                            : (unsigned char)(table[c] + c);
    const bool identity =
        itself ? (kind == PIECE_ADD && !is) : (kind == PIECE_CONST && !is);
    if (!identity) {
      if (r->n == PIECES)
        return false;
      unsigned low = c;
      if (!itself && kind == PIECE_ADD && low > 0 && !table[low - 1] &&
          (unsigned char)(low - 1) == (unsigned char)(0 - is) &&
          (!r->n || r->piece[r->n - 1].high < low - 1))
        low--;
      r->piece[r->n].low = (unsigned char)low;
      r->piece[r->n].high = (unsigned char)(to - 1);
      r->piece[r->n].is = is;
      r->piece[r->n++].kind = (unsigned char)kind;
    }
    c = to;
  }
  return true;
}
static bool ranges_of(const unsigned char *table, Ranges *r) {
  Ranges itself;
  const bool plain = ranges_from(table, false, r);
  if (!ranges_from(table, true, &itself))
    return plain;
  if (!plain || itself.n < r->n)
    *r = itself;
  return true;
}
/* The registers of vectors: the bytes as they were read, two to work in, the
   result, constants, and the sums from the last one down. */
enum { X_BYTES, X_MASK, X_OTHER, X_RESULT, X_CONSTANT, X_NEXT = 11, X_CARRY = 12, X_SUM = 15 };
enum { CONSTANTS = X_SUM + 1 - X_CONSTANT };
enum { /* the last byte of an operation on two of them, behind 66 0f */
       V_MOVE = 0x6f,
       V_EQUAL = 0x74,
       V_ADD_WIDE = 0xd4,
       V_LEAST = 0xda,
       V_AND = 0xdb,
       V_MOST = 0xde,
       V_WITHOUT = 0xdf, /* what the second has and the first not */
       V_OR = 0xeb,
       V_XOR = 0xef,
       V_TOTAL = 0xf6, /* each half: the sum of the 8 differences */
       V_SUB = 0xf8,
       V_ADD = 0xfc
};
typedef struct {
  unsigned char *at;
  unsigned n, room;
  unsigned char constant[CONSTANTS];
  unsigned nconstants, limit;
  bool full;
} Writer;
static void byte(Writer *o, unsigned v) {
  if (o->n == o->room)
    o->full = true;
  else
    o->at[o->n++] = (unsigned char)v;
}
static void four(Writer *o, uint32_t v) {
  for (unsigned k = 0; k < 4; k++)
    byte(o, v >> (8 * k) & 0xff);
}
/* prefix, rex if it is needed or asked for, 0f if so, the operation and two
   registers. */
static void pair(Writer *o, unsigned prefix, unsigned rex, bool two_bytes,
                 unsigned op, unsigned r, unsigned m) {
  if (prefix)
    byte(o, prefix);
  rex |= (r >= 8 ? 4u : 0) | (m >= 8 ? 1u : 0);
  if (rex)
    byte(o, 0x40 | rex);
  if (two_bytes)
    byte(o, 0x0f);
  byte(o, op);
  byte(o, 0xc0 | (r & 7) << 3 | (m & 7));
}
static void vector(Writer *o, unsigned op, unsigned to, unsigned from) {
  pair(o, 0x66, 0, true, op, to, from);
}
enum { WIDE_REX = 8 };
static void general(Writer *o, unsigned op, unsigned to, unsigned from) {
  pair(o, 0, WIDE_REX, false, op, from, to);
}
/* The sixteen bytes at base + index, to or from a register. */
static void sixteen(Writer *o, unsigned op, unsigned x, unsigned base,
                    unsigned index) {
  byte(o, 0xf3);
  const unsigned rex = (index >= 8 ? 2u : 0) | (base >= 8 ? 1u : 0);
  if (rex)
    byte(o, 0x40 | rex);
  byte(o, 0x0f);
  byte(o, op);
  byte(o, 0x44 | x << 3);
  byte(o, (index & 7) << 3 | (base & 7));
  byte(o, 0);
}
/* lea rax, [index + 16], and whether that is past the length. */
static void next_end(Writer *o, unsigned index, unsigned length) {
  byte(o, 0x48 | (index >= 8));
  byte(o, 0x8d);
  byte(o, 0x40 | (index & 7));
  if ((index & 7) == RSP)
    byte(o, 0x24);
  byte(o, 16);
  general(o, 0x39, RAX, length);
}
static bool has_constant(const Writer *o, unsigned v, unsigned *reg) {
  for (unsigned k = 0; k < o->nconstants; k++)
    if (o->constant[k] == v) {
      *reg = X_CONSTANT + k;
      return true;
    }
  return false;
}
/* The register that has a constant in each byte. */
static unsigned constant(Writer *o, unsigned v) {
  unsigned reg;
  if (has_constant(o, v, &reg))
    return reg;
  if (o->nconstants == o->limit) {
    o->full = true;
    return X_CONSTANT;
  }
  o->constant[o->nconstants++] = (unsigned char)v;
  return X_CONSTANT + o->nconstants - 1;
}
/* All ones in X_MASK for the bytes of a range, and 0 for the others. */
static void within(Writer *o, unsigned low, unsigned high) {
  vector(o, V_MOVE, X_MASK, X_BYTES);
  if (low == high)
    vector(o, V_EQUAL, X_MASK, constant(o, low));
  else if (!low || high == EVERY - 1) {
    vector(o, low ? V_MOST : V_LEAST, X_MASK, constant(o, low ? low : high));
    vector(o, V_EQUAL, X_MASK, X_BYTES);
  } else {
    vector(o, V_SUB, X_MASK, constant(o, low));
    vector(o, V_MOVE, X_OTHER, X_MASK);
    vector(o, V_LEAST, X_OTHER, constant(o, high - low));
    vector(o, V_EQUAL, X_MASK, X_OTHER);
  }
}
/* Put (c + is) mod 256 into X_OTHER, reusing -is as psubb when loaded. */
static void byte_plus(Writer *o, unsigned is) {
  unsigned reg;
  vector(o, V_MOVE, X_OTHER, X_BYTES);
  if (!is)
    return;
  if (has_constant(o, (unsigned char)(0 - is), &reg))
    vector(o, V_SUB, X_OTHER, reg);
  else
    vector(o, V_ADD, X_OTHER, constant(o, is));
}
/* A table for the sixteen bytes at once, in X_RESULT. */
static void apply(Writer *o, const Ranges *r) {
  if (r->itself || !r->n)
    vector(o, V_MOVE, X_RESULT, r->itself ? X_BYTES : constant(o, 0));
  for (unsigned k = 0; k < r->n; k++) {
    const unsigned low = r->piece[k].low, high = r->piece[k].high,
                   is = r->piece[k].is, kind = r->piece[k].kind;
    const bool first = !k && !r->itself;
    if (!low && high == EVERY - 1) {
      if (kind == PIECE_CONST)
        vector(o, first ? V_MOVE : V_ADD, X_RESULT, constant(o, is));
      else if (kind == PIECE_ADD) {
        byte_plus(o, is);
        vector(o, first ? V_MOVE : V_ADD, X_RESULT, X_OTHER);
      } else {
        vector(o, V_MOVE, X_OTHER, constant(o, is));
        vector(o, V_SUB, X_OTHER, X_BYTES);
        vector(o, first ? V_MOVE : V_ADD, X_RESULT, X_OTHER);
      }
      continue;
    }
    within(o, low, high);
    if (r->itself && kind == PIECE_ADD) {
      /* Ranges are disjoint and X_RESULT starts as X_BYTES, so add delta directly. */
      if (!is)
        continue;
      unsigned reg;
      if (has_constant(o, (unsigned char)(0 - is), &reg)) {
        vector(o, V_AND, X_MASK, reg);
        vector(o, V_SUB, X_RESULT, X_MASK);
      } else {
        vector(o, V_AND, X_MASK, constant(o, is));
        vector(o, V_ADD, X_RESULT, X_MASK);
      }
      continue;
    }
    if (r->itself) { /* clear what was there in this range */
      vector(o, V_MOVE, X_OTHER, X_MASK);
      vector(o, V_WITHOUT, X_OTHER, X_RESULT);
      vector(o, V_MOVE, X_RESULT, X_OTHER);
    }
    if (kind == PIECE_CONST) {
      if (is && is != EVERY - 1)
        vector(o, V_AND, X_MASK, constant(o, is));
      if (is)
        vector(o, first ? V_MOVE : V_ADD, X_RESULT, X_MASK);
      else if (first)
        vector(o, V_MOVE, X_RESULT, constant(o, 0));
    } else if (kind == PIECE_ADD) {
      byte_plus(o, is);
      vector(o, V_AND, X_OTHER, X_MASK);
      vector(o, first ? V_MOVE : V_ADD, X_RESULT, X_OTHER);
    } else {
      vector(o, V_MOVE, X_OTHER, constant(o, is));
      vector(o, V_SUB, X_OTHER, X_BYTES);
      vector(o, V_AND, X_OTHER, X_MASK);
      vector(o, first ? V_MOVE : V_ADD, X_RESULT, X_OTHER);
    }
  }
}
static bool in_place(const Work *w, uint32_t v, unsigned *reg) {
  const uint32_t place = located(w, v);
  *reg = place - PLACE_REG;
  return place >= PLACE_REG && place < PLACE_FRAME;
}
static void distance(Writer *o, unsigned at, unsigned to) {
  Writer there = {o->at, at - 4, o->room, {0}, 0, o->limit, false};
  four(&there, to - at);
}
static void wide_prologue(Writer *o, const Writer *body, const Turns *of,
                          unsigned length, unsigned index,
                          const unsigned sum[WIDE_SUMS], unsigned *large,
                          unsigned *few) {
  general(o, 0x89, RAX, length);
  general(o, 0x09, RAX, index);
  for (unsigned k = 0; k < of->nsums; k++)
    general(o, 0x09, RAX, sum[k]);
  byte(o, 0x48); /* shr rax, 55 */
  byte(o, 0xc1);
  byte(o, 0xe8);
  byte(o, 55);
  byte(o, 0x0f); /* jne to the end */
  byte(o, 0x85);
  four(o, 0);
  *large = o->n;
  next_end(o, index, length);
  byte(o, 0x0f); /* ja to the end */
  byte(o, 0x87);
  four(o, 0);
  *few = o->n;
  for (unsigned k = 0; k < body->nconstants; k++) {
    const unsigned x = X_CONSTANT + k;
    if (!body->constant[k]) {
      vector(o, V_XOR, x, x);
      continue;
    }
    byte(o, 0xb8); /* mov eax, movd and pshufd */
    four(o, body->constant[k] * UINT32_C(0x01010101));
    pair(o, 0x66, 0, true, 0x6e, x, RAX);
    pair(o, 0x66, 0, true, 0x70, x, x);
    byte(o, 0);
  }
  for (unsigned k = 0; k < of->nsums; k++)
    vector(o, V_XOR, X_SUM - k, X_SUM - k);
}
/* The code, for tables that it can have. */
static bool write_wide(const Work *w, const Trial *t, const Turns *of,
                       WideCode *out, Widened *say) {
  Ranges put, more[WIDE_SUMS];
  unsigned base, length, index, sum[WIDE_SUMS];
  bool changes = false;
  for (unsigned c = 0; c < EVERY; c++)
    changes |= of->byte[c] != c;
  if ((changes && !ranges_of(of->byte, &put)) || (!changes && !of->nsums) ||
      !in_place(w, value_of(w, t->storage), &base) ||
      !in_place(w, value_of(w, t->storage) + 1, &length) ||
      !in_place(w, w->slot_base[t->counter], &index))
    return false;
  for (unsigned k = 0; k < of->nsums; k++)
    if (!ranges_of(of->more[k], &more[k]) ||
        !in_place(w, w->slot_base[of->sum[k]], &sum[k]))
      return false;
  /* The turn first, since it says which constants there are. */
  const unsigned limit = CONSTANTS - of->nsums;
  unsigned char turn[WIDE_BYTES];
  Writer body = {turn, 0, WIDE_BYTES, {0}, 0, limit, false};
  const unsigned zero = of->nsums ? constant(&body, 0) : 0;
  sixteen(&body, 0x6f, X_BYTES, base, index);
  for (unsigned k = 0; k < of->nsums; k++) {
    apply(&body, &more[k]);
    vector(&body, V_TOTAL, X_RESULT, zero);
    vector(&body, V_ADD_WIDE, X_SUM - k, X_RESULT);
  }
  if (changes) {
    apply(&body, &put);
    sixteen(&body, 0x7f, X_RESULT, base, index);
  }
  Writer o = {out->bytes, 0, WIDE_BYTES, {0}, 0, limit, false};
  unsigned large, few;
  wide_prologue(&o, &body, of, length, index, sum, &large, &few);
  const unsigned again = o.n;
  for (unsigned k = 0; k < body.n; k++)
    byte(&o, turn[k]);
  pair(&o, 0, WIDE_REX, false, 0x83, 0, index); /* add index, 16 */
  byte(&o, 16);
  next_end(&o, index, length);
  byte(&o, 0x0f); /* jbe to the next turn */
  byte(&o, 0x86);
  four(&o, 0);
  const unsigned done = o.n;
  for (unsigned k = 0; k < of->nsums; k++) {
    vector(&o, V_MOVE, X_BYTES, X_SUM - k);
    pair(&o, 0x66, 0, true, 0x73, 3, X_BYTES); /* psrldq by 8 */
    byte(&o, 8);
    vector(&o, V_ADD_WIDE, X_BYTES, X_SUM - k);
    pair(&o, 0x66, WIDE_REX, true, 0x7e, X_BYTES, RAX); /* movq rax */
    general(&o, 0x01, sum[k], RAX);
  }
  if (o.full || body.full)
    return false;
  distance(&o, large, o.n);
  distance(&o, few, o.n);
  distance(&o, done, again);
  out->size = o.n;
  say->base = base;
  say->length = length;
  return true;
}
static void shift_bytes(Writer *o, bool left, unsigned x, unsigned n) {
  pair(o, 0x66, 0, true, 0x73, left ? 7 : 3, x);
  byte(o, n);
}
static bool table_eq(const unsigned char *a, const unsigned char *b) {
  return !memcmp(a, b, EVERY);
}
static bool table_zero(const unsigned char *a) {
  for (unsigned c = 0; c < EVERY; c++)
    if (a[c])
      return false;
  return true;
}
/* Code for a wide loop that also carries one bool state slot (`X_NEXT` = xmm11,
   `X_CARRY` = xmm12, up to 3 sums in xmm13..xmm15, up to 7 constants). */
static bool write_wide_state(const Work *w, const Trial *t, const Turns *of,
                             WideCode *out, Widened *say) {
  Ranges put, next_r, more[WIDE_SUMS];
  unsigned base, length, index, state_reg, sum[WIDE_SUMS];
  bool changes = false;
  for (unsigned c = 0; c < EVERY; c++)
    changes |= of->byte[c] != c;
  if ((changes && !ranges_of(of->byte, &put)) ||
      !in_place(w, value_of(w, t->storage), &base) ||
      !in_place(w, value_of(w, t->storage) + 1, &length) ||
      !in_place(w, w->slot_base[t->counter], &index) ||
      !in_place(w, w->slot_base[of->state], &state_reg))
    return false;
  unsigned char pos_mask[EVERY], neg_mask[EVERY];
  for (unsigned c = 0; c < EVERY; c++) {
    pos_mask[c] = of->next_state[c] ? 0xff : 0;
    neg_mask[c] = of->next_state[c] ? 0 : 0xff;
  }
  Ranges r_pos, r_neg;
  const bool ok_pos = ranges_of(pos_mask, &r_pos),
             ok_neg = ranges_of(neg_mask, &r_neg);
  if (!ok_pos && !ok_neg)
    return false;
  const bool invert = ok_neg && (!ok_pos || r_neg.n < r_pos.n);
  next_r = invert ? r_neg : r_pos;
  /* Mode for each sum: 0 = equal, 1 = only prev=0, 2 = only prev=1. */
  unsigned char mode[WIDE_SUMS], direct[WIDE_SUMS];
  for (unsigned k = 0; k < of->nsums; k++) {
    if (!in_place(w, w->slot_base[of->sum[k]], &sum[k]))
      return false;
    direct[k] = 0;
    if (table_eq(of->more[k], of->more1[k])) {
      mode[k] = 0;
      if (!ranges_of(of->more[k], &more[k]))
        return false;
    } else if (table_zero(of->more1[k])) {
      mode[k] = 1;
      bool matches = true;
      for (unsigned c = 0; matches && c < EVERY; c++)
        matches = of->more[k][c] == of->next_state[c];
      if (matches)
        direct[k] = 1;
      else if (!ranges_of(of->more[k], &more[k]))
        return false;
    } else if (table_zero(of->more[k])) {
      mode[k] = 2;
      bool matches = true;
      for (unsigned c = 0; matches && c < EVERY; c++)
        matches = of->more1[k][c] == of->next_state[c];
      if (matches)
        direct[k] = 1;
      else if (!ranges_of(of->more1[k], &more[k]))
        return false;
    } else
      return false;
  }
  const unsigned limit = X_NEXT - X_CONSTANT; /* xmm4..xmm10 */
  unsigned char turn[WIDE_BYTES];
  Writer body = {turn, 0, WIDE_BYTES, {0}, 0, limit, false};
  const unsigned zero = of->nsums ? constant(&body, 0) : 0;
  sixteen(&body, 0x6f, X_BYTES, base, index);
  apply(&body, &next_r);
  vector(&body, V_MOVE, X_NEXT, X_RESULT);
  for (unsigned k = 0; k < of->nsums; k++) {
    if (mode[k] == 0)
      apply(&body, &more[k]);
    else {
      if (!direct[k])
        apply(&body, &more[k]);
      vector(&body, V_MOVE, X_MASK, X_NEXT);
      shift_bytes(&body, true, X_MASK, 1);
      vector(&body, V_OR, X_MASK, X_CARRY);
      const bool want_inv_prev = (mode[k] == 1) == invert;
      if (direct[k]) {
        const unsigned one = constant(&body, 1);
        if (mode[k] == 1 && invert) {
          vector(&body, V_MOVE, X_RESULT, X_NEXT);
          vector(&body, V_WITHOUT, X_RESULT, X_MASK);
        } else if (mode[k] == 2 && !invert) {
          vector(&body, V_MOVE, X_RESULT, X_NEXT);
          vector(&body, V_AND, X_RESULT, X_MASK);
        } else if (mode[k] == 1) {
          vector(&body, V_MOVE, X_RESULT, X_MASK);
          vector(&body, V_WITHOUT, X_RESULT, X_NEXT);
        } else {
          vector(&body, V_MOVE, X_RESULT, X_MASK);
          vector(&body, V_OR, X_RESULT, X_NEXT);
          vector(&body, V_EQUAL, X_RESULT, zero);
        }
        vector(&body, V_AND, X_RESULT, one);
      } else if (want_inv_prev) {
        vector(&body, V_AND, X_RESULT, X_MASK);
      } else {
        vector(&body, V_MOVE, X_OTHER, X_MASK);
        vector(&body, V_WITHOUT, X_OTHER, X_RESULT);
        vector(&body, V_MOVE, X_RESULT, X_OTHER);
      }
    }
    vector(&body, V_TOTAL, X_RESULT, zero);
    vector(&body, V_ADD_WIDE, X_SUM - k, X_RESULT);
  }
  vector(&body, V_MOVE, X_CARRY, X_NEXT);
  shift_bytes(&body, false, X_CARRY, 15);
  if (changes) {
    apply(&body, &put);
    sixteen(&body, 0x7f, X_RESULT, base, index);
  }
  Writer o = {out->bytes, 0, WIDE_BYTES, {0}, 0, limit, false};
  unsigned large, few;
  wide_prologue(&o, &body, of, length, index, sum, &large, &few);
  general(&o, 0x89, RAX, state_reg);
  if (invert) {
    byte(&o, 0x83);
    byte(&o, 0xf0);
    byte(&o, 1); /* xor eax, 1 */
  }
  byte(&o, 0xf7);
  byte(&o, 0xd8); /* neg eax */
  byte(&o, 0x0f);
  byte(&o, 0xb6);
  byte(&o, 0xc0); /* movzx eax, al */
  pair(&o, 0x66, 0, true, 0x6e, X_CARRY, RAX);
  const unsigned again = o.n;
  for (unsigned k = 0; k < body.n; k++)
    byte(&o, turn[k]);
  pair(&o, 0, WIDE_REX, false, 0x83, 0, index); /* add index, 16 */
  byte(&o, 16);
  next_end(&o, index, length);
  byte(&o, 0x0f); /* jbe to the next turn */
  byte(&o, 0x86);
  four(&o, 0);
  const unsigned done = o.n;
  for (unsigned k = 0; k < of->nsums; k++) {
    vector(&o, V_MOVE, X_BYTES, X_SUM - k);
    shift_bytes(&o, false, X_BYTES, 8);
    vector(&o, V_ADD_WIDE, X_BYTES, X_SUM - k);
    pair(&o, 0x66, WIDE_REX, true, 0x7e, X_BYTES, RAX);
    general(&o, 0x01, sum[k], RAX);
  }
  pair(&o, 0x66, 0, true, 0x7e, X_CARRY, RAX);
  byte(&o, 0x83);
  byte(&o, 0xe0);
  byte(&o, 1); /* and eax, 1 */
  if (invert) {
    byte(&o, 0x83);
    byte(&o, 0xf0);
    byte(&o, 1); /* xor eax, 1 */
  }
  general(&o, 0x89, state_reg, RAX);
  if (o.full || body.full)
    return false;
  distance(&o, large, o.n);
  distance(&o, few, o.n);
  distance(&o, done, again);
  out->size = o.n;
  say->base = base;
  say->length = length;
  return true;
}
void x64_widen(Work *w, const Loop *loop) {
  const Block *block = &w->p->blocks[w->f->block];
  Trial t = {.w = w,
             .block = block,
             .head = loop->first,
             .first = block[loop->first].first,
             .end = block[loop->last].end,
             .storage = NOWHERE,
             .counter = NOWHERE,
             .state_slot = NOWHERE};
  Turns of = {.nsums = 0};
  if (w->nwide == WIDE_LOOPS || block[loop->before].term != JUMP ||
      t.end <= t.first || t.end - t.first > TURN)
    return;
  for (uint32_t k = 0; k < w->nlasting; k++)
    if (w->lasting[k].first == loop->first)
      return;
  for (uint32_t k = 0; k < w->nfacts; k++)
    if (w->fact[k].block == loop->first && w->fact[k].kind == FACT_DONE)
      return;
  WideCode *to = &w->wide[w->nwide];
  Widened *say = &w->widened[w->nwide];
  if (all_turns(&t, &of) && write_wide(w, &t, &of, to, say)) {
    say->before = loop->before;
    say->dst_base = say->dst_length = 0;
    w->nwide++;
    return;
  }
  const uint32_t slots = w->f->slot_end - w->f->slot;
  for (uint32_t s = 0; s < slots; s++) {
    if (w->p->slots[w->f->slot + s] != BOOL || !wanted(w, loop->first, s))
      continue;
    Trial ts = {.w = w,
                .block = block,
                .head = loop->first,
                .first = block[loop->first].first,
                .end = block[loop->last].end,
                .storage = NOWHERE,
                .counter = NOWHERE,
                .state_slot = s};
    if (all_turns_state(&ts, s, &of) && write_wide_state(w, &ts, &of, to, say)) {
      say->before = loop->before;
      say->dst_base = say->dst_length = 0;
      w->nwide++;
      return;
    }
  }
  if (x64_widen_two(w, loop, to, say)) {
    say->before = loop->before;
    w->nwide++;
  }
}
