/* Two-slice byte loops that go sixteen bytes at a time: reads src[i],
   writes dst[i], and may add 0..255 to up to four u64 sums. Every result
   depends only on src[i] and dst[i] is written on every byte value.

   The prologue checks that lengths, counter and sums are below 2^55, that
   dst < src or dst - src >= 16 (so a 16-byte chunk always produces the same
   bytes as forward byte-by-byte execution), and that counter + 16 fits inside
   both src and dst. When any check fails, the scalar loop handles everything
   and keeps every trap and span. */
#include "backend/native/x64/build.h"
#include <string.h>
enum { EVERY = 256, TURN = 96, PIECES = 8, STEPS = 32, NAMED = 16 };
typedef struct {
  enum { NOTHING, NUMERAL, OF_SLOT, OF_LEN } kind;
  uint32_t of;
  uint64_t n;
} Known;
typedef struct {
  const Work *w;
  const Block *block;
  uint32_t head;
  unsigned first, end;
  unsigned src, dst, cond; /* slice registers, or NOWHERE */
  uint32_t counter;        /* slot, or NOWHERE */
  Known made[TURN], slot[NAMED];
  uint32_t name[NAMED], named;
  bool raised[NAMED];
  uint64_t byte, out;
  bool wrote;
} Trial;
static bool unsigned_number(unsigned type) {
  return type == BOOL || (is_integer(type) && !is_signed(type));
}
static bool settle_step(const Inst *i, uint64_t x, uint64_t y, uint64_t *v) {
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
static Known known_as(const Trial *t, unsigned reg) {
  const Inst *i = &t->w->p->ins[reg];
  if (i->op == CONSTANT)
    return (Known){.kind = NUMERAL, .n = i->value};
  return reg >= t->first && reg < t->end ? t->made[reg - t->first]
                                         : (Known){.kind = NOTHING};
}
static bool at_counter(const Trial *t, const Inst *i) {
  const Known at = known_as(t, i->arg[1]);
  return at.kind == OF_SLOT && !at.n && at.of == t->counter && !i->target;
}
static bool byte_slice(const Trial *t, unsigned reg) {
  const Inst *of = &t->w->p->ins[reg];
  return reg < t->first && reference(of->type) && of->elem == U8 &&
         !frame_array(of);
}
static Known *slot_at(Trial *t, const Inst *i) {
  const uint32_t name = (uint32_t)i->target - t->w->f->slot;
  uint32_t k = 0;
  while (k < t->named && t->name[k] != name)
    k++;
  if (k == NAMED)
    return NULL;
  if (k == t->named) {
    t->name[t->named++] = name;
    t->slot[k] = (Known){.kind = OF_SLOT, .of = name};
  }
  return &t->slot[k];
}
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
    if (i->target || !byte_slice(t, i->arg[0]))
      return false;
    *to = (Known){.kind = OF_LEN, .of = i->arg[0]};
    return true;
  }
  if (i->op == INDEX) {
    if (i->type != U8 || !at_counter(t, i) || !byte_slice(t, i->arg[0]))
      return false;
    if (i->arg[0] == t->dst)
      return false;
    if (t->src != NOWHERE && t->src != i->arg[0])
      return false;
    t->src = i->arg[0];
    *to = (Known){.kind = NUMERAL, .n = t->byte};
    return true;
  }
  if (i->op == SET) {
    const Known v = known_as(t, i->arg[2]);
    if (i->elem != U8 || v.kind != NUMERAL || !at_counter(t, i) ||
        !byte_slice(t, i->arg[0]))
      return false;
    if (i->arg[0] == t->src)
      return false;
    if (t->dst != NOWHERE && t->dst != i->arg[0])
      return false;
    t->dst = i->arg[0];
    t->out = v.n;
    t->wrote = true;
    return true;
  }
  if (!plain(i->op) || !i->n || i->n > 2 || !unsigned_number(i->type))
    return false;
  a = known_as(t, i->arg[0]);
  if (i->n == 2)
    b = known_as(t, i->arg[1]);
  if (i->op == LT && a.kind == OF_SLOT && !a.n && b.kind == OF_LEN) {
    if ((t->counter != NOWHERE && t->counter != a.of) ||
        (t->cond != NOWHERE && t->cond != b.of))
      return false;
    t->counter = a.of;
    t->cond = b.of;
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
static bool try_turn(Trial *t, unsigned byte) {
  const Work *w = t->w;
  for (uint32_t k = 0; k < t->named; k++)
    t->slot[k] = (Known){.kind = OF_SLOT, .of = t->name[k]};
  t->byte = byte;
  t->out = 0;
  t->wrote = false;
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
      return t->wrote;
    if (b < t->head)
      return false;
  }
  return false;
}
typedef struct {
  unsigned char byte[EVERY];
  unsigned char more[WIDE_SUMS][EVERY];
  uint32_t sum[WIDE_SUMS];
  unsigned nsums;
} Turns;
static bool wanted(const Work *w, uint32_t head, uint32_t slot) {
  const uint32_t d = w->dense[w->slot_base[slot]];
  return d != NOWHERE &&
         w->live[(size_t)head * w->words + d / 64] >> (d % 64) & 1;
}
static bool all_turns(Trial *t, Turns *of) {
  const Work *w = t->w;
  for (unsigned byte = 0; byte < EVERY; byte++) {
    if (!try_turn(t, byte) || t->counter == NOWHERE || t->src == NOWHERE ||
        t->dst == NOWHERE || t->src == t->dst ||
        (t->cond != t->src && t->cond != t->dst))
      return false;
    of->byte[byte] = (unsigned char)t->out;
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
        continue;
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
  for (uint32_t s = 0; s < t->named; s++) {
    unsigned at = 0;
    while (at < of->nsums && of->sum[at] != t->name[s])
      at++;
    if (t->raised[s] && t->name[s] != t->counter && at == of->nsums)
      return false;
  }
  for (unsigned a = 1; a < of->nsums; a++)
    for (unsigned b = a; b && of->sum[b] < of->sum[b - 1]; b--) {
      unsigned char tmp[EVERY];
      const uint32_t s = of->sum[b];
      of->sum[b] = of->sum[b - 1];
      of->sum[b - 1] = s;
      memcpy(tmp, of->more[b], EVERY);
      memcpy(of->more[b], of->more[b - 1], EVERY);
      memcpy(of->more[b - 1], tmp, EVERY);
    }
  return true;
}
/* Table compression into disjoint ranges (PIECE_CONST, PIECE_ADD, PIECE_SUB). */
enum { PIECE_CONST, PIECE_ADD, PIECE_SUB };
typedef struct {
  bool itself;
  unsigned n;
  struct {
    unsigned char low, high, is, kind;
  } piece[PIECES];
} Ranges;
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
/* SSE2 emitter helpers. */
enum { X_BYTES, X_MASK, X_OTHER, X_RESULT, X_CONSTANT, X_SUM = 15 };
enum { CONSTANTS = X_SUM + 1 - X_CONSTANT };
enum {
  V_MOVE = 0x6f,
  V_EQUAL = 0x74,
  V_ADD_WIDE = 0xd4,
  V_LEAST = 0xda,
  V_AND = 0xdb,
  V_MOST = 0xde,
  V_WITHOUT = 0xdf,
  V_XOR = 0xef,
  V_TOTAL = 0xf6,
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
static void lea_next(Writer *o, unsigned index) {
  byte(o, 0x48 | (index >= 8));
  byte(o, 0x8d);
  byte(o, 0x40 | (index & 7));
  if ((index & 7) == RSP)
    byte(o, 0x24);
  byte(o, 16);
}
static bool has_constant(const Writer *o, unsigned v, unsigned *reg) {
  for (unsigned k = 0; k < o->nconstants; k++)
    if (o->constant[k] == v) {
      *reg = X_CONSTANT + k;
      return true;
    }
  return false;
}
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
    if (r->itself) {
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
static bool write_wide_two(const Work *w, const Trial *t, const Turns *of,
                           WideCode *out, Widened *say) {
  Ranges put, more[WIDE_SUMS];
  unsigned sb, sl, db, dl, index, sum[WIDE_SUMS];
  bool changes = false;
  for (unsigned c = 0; c < EVERY; c++)
    changes |= of->byte[c] != c;
  if ((changes && !ranges_of(of->byte, &put)) ||
      !in_place(w, value_of(w, t->src), &sb) ||
      !in_place(w, value_of(w, t->src) + 1, &sl) ||
      !in_place(w, value_of(w, t->dst), &db) ||
      !in_place(w, value_of(w, t->dst) + 1, &dl) ||
      !in_place(w, w->slot_base[t->counter], &index))
    return false;
  if (sb == RAX || sl == RAX || db == RAX || dl == RAX || index == RAX ||
      index == sb || index == sl || index == db || index == dl)
    return false;
  for (unsigned k = 0; k < of->nsums; k++) {
    if (!ranges_of(of->more[k], &more[k]) ||
        !in_place(w, w->slot_base[of->sum[k]], &sum[k]) || sum[k] == RAX ||
        sum[k] == sb || sum[k] == sl || sum[k] == db || sum[k] == dl ||
        sum[k] == index)
      return false;
  }
  const unsigned limit = CONSTANTS - of->nsums;
  unsigned char turn[WIDE_BYTES];
  Writer body = {turn, 0, WIDE_BYTES, {0}, 0, limit, false};
  const unsigned zero = of->nsums ? constant(&body, 0) : 0;
  sixteen(&body, 0x6f, X_BYTES, sb, index);
  for (unsigned k = 0; k < of->nsums; k++) {
    apply(&body, &more[k]);
    vector(&body, V_TOTAL, X_RESULT, zero);
    vector(&body, V_ADD_WIDE, X_SUM - k, X_RESULT);
  }
  if (changes) {
    apply(&body, &put);
    sixteen(&body, 0x7f, X_RESULT, db, index);
  } else {
    sixteen(&body, 0x7f, X_BYTES, db, index);
  }
  const bool same_len = sl == dl;
  Writer o = {out->bytes, 0, WIDE_BYTES, {0}, 0, limit, false};
  general(&o, 0x89, RAX, sl);
  if (!same_len)
    general(&o, 0x09, RAX, dl);
  general(&o, 0x09, RAX, index);
  for (unsigned k = 0; k < of->nsums; k++)
    general(&o, 0x09, RAX, sum[k]);
  byte(&o, 0x48); /* shr rax, 55 */
  byte(&o, 0xc1);
  byte(&o, 0xe8);
  byte(&o, 55);
  byte(&o, 0x0f); /* jne skip */
  byte(&o, 0x85);
  four(&o, 0);
  const unsigned large = o.n;
  /* Skip when dst >= src && dst - src < 16. Equal addresses are among those: a
     turn that writes before it reads would see its own byte. */
  general(&o, 0x39, db, sb); /* cmp db, sb */
  byte(&o, 0x72);            /* jb ok */
  const unsigned ok_disp = o.n;
  byte(&o, 0);
  general(&o, 0x89, RAX, db); /* mov rax, db */
  general(&o, 0x29, RAX, sb); /* sub rax, sb */
  byte(&o, 0x48);             /* cmp rax, 16 */
  byte(&o, 0x83);
  byte(&o, 0xf8);
  byte(&o, 16);
  byte(&o, 0x0f); /* jb skip */
  byte(&o, 0x82);
  four(&o, 0);
  const unsigned overlap = o.n;
  if (o.n - (ok_disp + 1) > 127 || o.full)
    return false;
  o.at[ok_disp] = (unsigned char)(o.n - (ok_disp + 1));
  lea_next(&o, index);
  general(&o, 0x39, RAX, sl);
  byte(&o, 0x0f); /* ja skip */
  byte(&o, 0x87);
  four(&o, 0);
  const unsigned few_src = o.n;
  unsigned few_dst = 0;
  if (!same_len) {
    general(&o, 0x39, RAX, dl);
    byte(&o, 0x0f); /* ja skip */
    byte(&o, 0x87);
    four(&o, 0);
    few_dst = o.n;
  }
  for (unsigned k = 0; k < body.nconstants; k++) {
    const unsigned x = X_CONSTANT + k;
    if (!body.constant[k]) {
      vector(&o, V_XOR, x, x);
      continue;
    }
    byte(&o, 0xb8);
    four(&o, body.constant[k] * UINT32_C(0x01010101));
    pair(&o, 0x66, 0, true, 0x6e, x, RAX);
    pair(&o, 0x66, 0, true, 0x70, x, x);
    byte(&o, 0);
  }
  for (unsigned k = 0; k < of->nsums; k++)
    vector(&o, V_XOR, X_SUM - k, X_SUM - k);
  const unsigned again = o.n;
  for (unsigned k = 0; k < body.n; k++)
    byte(&o, turn[k]);
  pair(&o, 0, WIDE_REX, false, 0x83, 0, index); /* add index, 16 */
  byte(&o, 16);
  lea_next(&o, index);
  unsigned exit_src = 0;
  if (same_len) {
    general(&o, 0x39, RAX, sl);
    byte(&o, 0x0f); /* jbe again */
    byte(&o, 0x86);
    four(&o, 0);
  } else {
    general(&o, 0x39, RAX, sl);
    byte(&o, 0x0f); /* ja flush */
    byte(&o, 0x87);
    four(&o, 0);
    exit_src = o.n;
    general(&o, 0x39, RAX, dl);
    byte(&o, 0x0f); /* jbe again */
    byte(&o, 0x86);
    four(&o, 0);
  }
  const unsigned back = o.n;
  const unsigned flush = o.n;
  for (unsigned k = 0; k < of->nsums; k++) {
    vector(&o, V_MOVE, X_BYTES, X_SUM - k);
    pair(&o, 0x66, 0, true, 0x73, 3, X_BYTES); /* psrldq 8 */
    byte(&o, 8);
    vector(&o, V_ADD_WIDE, X_BYTES, X_SUM - k);
    pair(&o, 0x66, WIDE_REX, true, 0x7e, X_BYTES, RAX);
    general(&o, 0x01, sum[k], RAX);
  }
  if (o.full || body.full)
    return false;
  distance(&o, large, o.n);
  distance(&o, overlap, o.n);
  distance(&o, few_src, o.n);
  if (!same_len) {
    distance(&o, few_dst, o.n);
    distance(&o, exit_src, flush);
  }
  distance(&o, back, again);
  out->size = o.n;
  say->base = sb;
  say->length = sl;
  say->dst_base = db;
  say->dst_length = dl;
  return true;
}
bool x64_widen_two(Work *w, const Loop *loop, WideCode *to, Widened *say) {
  const Block *block = &w->p->blocks[w->f->block];
  Trial t = {.w = w,
             .block = block,
             .head = loop->first,
             .first = block[loop->first].first,
             .end = block[loop->last].end,
             .src = NOWHERE,
             .dst = NOWHERE,
             .cond = NOWHERE,
             .counter = NOWHERE};
  Turns of = {.nsums = 0};
  return all_turns(&t, &of) && write_wide_two(w, &t, &of, to, say);
}
