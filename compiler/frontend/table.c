/* Arrays of structs of 2027. A table is a struct that owns buffers: `len`,
   which holds how many rows there are, how many fit, how many the index of
   keys has and whether the index is stale, `.slots`, that index, and one
   buffer for each field of the row, with the field's name. A field of Text has
   two: TEXT_ROOM bytes for each row, and how many of them it uses. So a column
   is a buffer like any other, which can be summed or lent, and EryIR, its
   validator and the backends have nothing new. The key of a row is its first
   field, and std::core finds it. */
#include "frontend/parser.h"
enum { TEXT_ROOM = 128, COUNT = 0, ROOM = 1, STALE = 3, MARKS = 4 };
enum { USED, SLOTS_, FIRST }; /* the parts of a table */
static const Type *row_of(const Parser *p, unsigned table) {
  return &p->ir->types[p->front->type_inner[table - TYPE_FIRST] - TYPE_FIRST];
}
unsigned table_of(Parser *p, uint32_t type_) {
  const uint32_t t = settle(&p->types, type_);
  return p->later && t >= TYPE_FIRST && t < OPEN && is_struct(p->ir, t) &&
                 p->front->type_meta[t - TYPE_FIRST] == 3
             ? t
             : 0;
}
static unsigned field_of(const Parser *p, unsigned table, unsigned k) {
  return p->ir->field_type[row_of(p, table)->first + k];
}
static bool is_words(unsigned field) { return field == BUFFER + U8; }
/* The first part of the k-th field. */
static unsigned part_of(const Parser *p, unsigned table, unsigned k) {
  unsigned part = FIRST;
  for (unsigned j = 0; j < k; j++)
    part += is_words(field_of(p, table, j)) ? 2 : 1;
  return part;
}
/* The element type of a column: an enum is held as its backing type. */
static uint32_t held_as(const Parser *p, unsigned field) {
  return is_enum(p->ir, field) ? p->ir->types[field - TYPE_FIRST].backing
                               : field;
}
/* A table that is being used, by its name. */
typedef struct {
  Bind b;
  unsigned type;
  Span at;
} Table;
static Table table_at(const Parser *p, unsigned id, unsigned type_, Span at) {
  return (Table){.b = p->bind[id], .type = type_, .at = at};
}
static Access column(const Table *t, unsigned part, uint32_t elem) {
  return (Access){.base = t->b.index,
                  .part = (uint16_t)part,
                  .elem = elem,
                  .root = origin_of(t->b.index, part),
                  .lend = true,
                  .at = t->at};
}
static bool number(Parser *p, uint64_t n, Span at, Value *out) {
  *out = (Value){.type = U64, .at = at};
  return push(p, (Inst){.op = CONSTANT, .type = U64, .at = at, .value = n},
              &out->reg);
}
static bool get(Parser *p, const Table *t, unsigned part, uint32_t elem,
                uint32_t index, Value *out) {
  Access a = column(t, part, elem);
  a.index = index;
  *out = (Value){.at = t->at};
  return element(p, &a, t->at, out);
}
static bool set(Parser *p, const Table *t, unsigned part, uint32_t elem,
                uint32_t index, uint32_t value) {
  Inst i = {.op = SET,
            .at = t->at,
            .elem = (unsigned char)elem,
            .n = 3,
            .target = (uint16_t)part};
  i.arg[0] = t->b.index;
  i.arg[1] = index;
  i.arg[2] = value;
  return push(p, i, NULL);
}
static bool read_mark(Parser *p, const Table *t, unsigned k, Value *out) {
  Value at;
  return number(p, k, t->at, &at) && get(p, t, USED, U64, at.reg, out);
}
static bool write_mark(Parser *p, const Table *t, unsigned k, uint32_t value) {
  Value at;
  return number(p, k, t->at, &at) && set(p, t, USED, U64, at.reg, value);
}
static bool stale(Parser *p, const Table *t) {
  Value one;
  return number(p, 1, t->at, &one) && write_mark(p, t, STALE, one.reg);
}
/* The window from `low` to `high` of a column, or the whole of it. */
static bool window(Parser *p, const Table *t, unsigned part, uint32_t elem,
                   const Value *low, const Value *high, Value *out) {
  Access a = column(t, part, elem);
  if (!low)
    return all_of(p, &a, t->at, out);
  a.slice = true;
  a.index = low->reg;
  a.high = high->reg;
  *out = (Value){.at = t->at};
  return element(p, &a, t->at, out);
}
/* The rows that there are of a column of numbers. */
static bool live(Parser *p, const Table *t, unsigned part, uint32_t elem,
                 Value *out) {
  Value zero, count;
  return number(p, 0, t->at, &zero) && read_mark(p, t, COUNT, &count) &&
         window(p, t, part, elem, &zero, &count, out);
}
/* Traps unless the row is one of those there are: reading it from the window
   of a column is what checks it. */
static bool within_rows(Parser *p, const Table *t, uint32_t index) {
  Value rows;
  const unsigned k = field_of(p, t->type, 0);
  const uint32_t elem = is_words(k) ? U8 : held_as(p, k);
  /* A column of Text has more places than rows, so its lengths are asked. */
  if (!live(p, t, part_of(p, t->type, 0) + (is_words(k) ? 1 : 0),
            is_words(k) ? U64 : elem, &rows))
    return false;
  Inst i = {.op = INDEX, .at = t->at, .n = 2};
  i.arg[0] = rows.reg;
  i.arg[1] = index;
  Value unused = {.at = t->at};
  return emit_open(p, i, is_words(k) ? U64 : elem, &unused);
}
/* An `if` with nothing else, around what follows up to `done`. */
typedef struct {
  unsigned head;
} If;
static bool when(Parser *p, uint32_t condition, Span at, If *f) {
  f->head = p->block;
  close_block(p, BRANCH, condition, at);
  if (!open_block(p, at))
    return false;
  p->ir->blocks[f->head].to = p->block;
  return true;
}
static bool done(Parser *p, const If *f, Span at) {
  const unsigned from = p->block;
  close_block(p, JUMP, 0, at);
  if (!open_block(p, at))
    return false;
  p->ir->blocks[from].to = p->block;
  p->ir->blocks[f->head].other = p->block;
  return true;
}
/* The bytes of the row's Text, where they are. */
static bool words_of(Parser *p, const Table *t, unsigned part, uint32_t index,
                     Value *out) {
  Value low = {.type = U64, .at = t->at, .reg = index}, room, length, high;
  if (!number(p, TEXT_ROOM, t->at, &room) ||
      !combine(p, MUL, t->at, &low, &room) ||
      !get(p, t, part + 1, U64, index, &length))
    return false;
  high = low;
  if (!combine(p, ADD, t->at, &high, &length) ||
      !window(p, t, part, U8, &low, &high, out))
    return false;
  out->text = true;
  return true;
}
/* What std::core does to the columns of Text and to the marks. */
static bool core(Parser *p, const char *name_, Value *args, unsigned n, Span at,
                 Value *out) {
  return library_call(p, USE_CORE, name_, args, n, at, out);
}
static bool load(Parser *p, const Table *t, unsigned k, uint32_t index,
                 bool copy, Value *out) {
  const unsigned field = field_of(p, t->type, k);
  const unsigned part = part_of(p, t->type, k);
  Value held;
  if (is_words(field)) {
    if (!words_of(p, t, part, index, &held))
      return false;
    if (!copy) {
      *out = held;
      return true;
    }
    *out = (Value){.at = t->at};
    if (!core(p, "copied", &held, 1, t->at, out))
      return false;
    out->text = true;
    return true;
  }
  if (!get(p, t, part, held_as(p, field), index, &held))
    return false;
  if (!is_enum(p->ir, field)) {
    *out = held;
    return true;
  }
  *out = (Value){.at = t->at};
  return convert(p, (unsigned char)field, t->at, &held, out);
}
/* Marks the index stale if a row that there is gets another key. A row that is
   being added needs no mark, as the next search indexes it. */
static bool rekeyed(Parser *p, const Table *t, uint32_t index,
                    const Value *key) {
  const unsigned field = field_of(p, t->type, 0);
  const unsigned part = part_of(p, t->type, 0);
  if (!is_words(field) && field != U64 && field != I64)
    return true; /* a table that is never searched */
  Value args[5], none;
  unsigned n = 2;
  if (!window(p, t, USED, U64, NULL, NULL, &args[0]) ||
      !window(p, t, part, is_words(field) ? U8 : field, NULL, NULL, &args[1]))
    return false;
  if (is_words(field) &&
      !window(p, t, part + 1, U64, NULL, NULL, &args[n++]))
    return false;
  args[n++] = (Value){.type = U64, .at = t->at, .reg = index};
  args[n++] = *key;
  return core(p,
              is_words(field) ? "rekey_text"
              : field == I64  ? "rekey_int"
                              : "rekey_uint",
              args, n, t->at, &none);
}
/* Stores one field of a row that is there or is being added. */
static bool put(Parser *p, const Table *t, unsigned k, uint32_t index,
                Value *v) {
  const unsigned field = field_of(p, t->type, k);
  const unsigned part = part_of(p, t->type, k);
  if (k == 0 && !rekeyed(p, t, index, v))
    return false;
  if (is_words(field)) {
    Value args[4], none;
    if (!window(p, t, part, U8, NULL, NULL, &args[0]) ||
        !window(p, t, part + 1, U64, NULL, NULL, &args[1]))
      return false;
    args[2] = (Value){.type = U64, .at = t->at, .reg = index};
    args[3] = *v;
    return core(p, "set_text", args, 4, t->at, &none);
  }
  Value held = *v;
  if (is_enum(p->ir, field) &&
      !convert(p, (unsigned char)held_as(p, field), t->at, v, &held))
    return false;
  return set(p, t, part, held_as(p, field), index, held.reg);
}
static bool can_write(Parser *p, const Table *t) {
  if (!t->b.mut && !t->b.lend)
    return fail(p, 209, t->at, "binding is not mutable");
  for (unsigned part = 0, n = p->ir->types[t->type - TYPE_FIRST].count;
       part < n; part++) {
    if (viewed(p, origin_of(t->b.index, part)))
      return fail(p, 216, t->at, "storage is read by a view in scope");
    written(p, origin_of(t->b.index, part));
  }
  return true;
}
/* The members of a row value, Text as a view of the bytes that the value owns.
   A value that no name holds is kept until the statement ends. */
static bool parts_of(Parser *p, const Table *t, Value *v, Value *part) {
  const unsigned row = p->front->type_inner[t->type - TYPE_FIRST];
  const Type *d = row_of(p, t->type);
  uint32_t base = v->reg;
  bool owns = v->owner;
  if (v->implied) {
    const Bind b = p->bind[v->implied - 1];
    if (moved_away(p, &b, v->at))
      return false;
    base = b.index;
    owns = b.owner;
  } else if (owns)
    p->temp[p->ntemps++] = v->reg;
  for (unsigned k = 0; k < d->count; k++) {
    const unsigned field = field_of(p, t->type, k);
    Path path_ = {.n = 1, .member = {(uint16_t)k}};
    path_.type[0] = (unsigned char)row;
    path_.type[1] = (unsigned char)field;
    unsigned leaf, at_part;
    locate(p, &path_, &leaf, &at_part);
    part[k] = (Value){.type = field, .at = t->at};
    if (is_words(field)) {
      Access a = {.base = base,
                  .part = (uint16_t)at_part,
                  .elem = U8,
                  .root = origin_of(base, at_part),
                  .at = t->at};
      if (!all_of(p, &a, t->at, &part[k]))
        return false;
      part[k].text = true;
    } else {
      Inst i = {.op = owns ? EXTRACT : FIELD,
                .type = (unsigned char)field,
                .at = t->at,
                .n = 1,
                .target = (uint16_t)(owns ? leaf : k)};
      i.arg[0] = base;
      if (!push(p, i, &part[k].reg))
        return false;
    }
  }
  return true;
}
/* A value of the row, from the next expression. */
static bool row_value(Parser *p, const Table *t, Value *v, unsigned depth) {
  const unsigned row = p->front->type_inner[t->type - TYPE_FIRST];
  /* A name that owns its Text keeps it, as the table copies the bytes. */
  p->lends = true;
  return expression(p, v, depth + 1) && require(p, v, row, v->at);
}
/* Stores the parts of a row at `index`, which is there or is the next. */
static bool store_row(Parser *p, const Table *t, uint32_t index, Value *part) {
  const Type *d = row_of(p, t->type);
  for (unsigned k = 0; k < d->count; k++)
    if (!put(p, t, k, index, &part[k]))
      return false;
  return true;
}
/* Whether every Text of a row has room. */
static bool fits(Parser *p, const Table *t, Value *part, Value *ok) {
  const Type *d = row_of(p, t->type);
  for (unsigned k = 0; k < d->count; k++) {
    if (!is_words(field_of(p, t->type, k)))
      continue;
    Value args[2] = {part[k], *ok};
    if (!core(p, "fits_row", args, 2, t->at, ok))
      return false;
  }
  return true;
}
/* Stores the row at `index` if there is room and it fits, and counts it if it
   is the next one. Gives whether it did. */
static bool stored(Parser *p, const Table *t, uint32_t index, Value *part,
                   Value *out) {
  Value args[2], ok;
  if (!window(p, t, USED, U64, NULL, NULL, &args[0]))
    return false;
  args[1] = (Value){.type = U64, .at = t->at, .reg = index};
  if (!core(p, "has_room", args, 2, t->at, &ok) || !fits(p, t, part, &ok))
    return false;
  If f;
  if (!when(p, ok.reg, t->at, &f) || !store_row(p, t, index, part))
    return false;
  Value grow[2], none;
  if (!window(p, t, USED, U64, NULL, NULL, &grow[0]))
    return false;
  grow[1] = (Value){.type = U64, .at = t->at, .reg = index};
  if (!core(p, "grow", grow, 2, t->at, &none) || !done(p, &f, t->at))
    return false;
  *out = ok;
  return true;
}
/* Takes a row away and puts the last one in its place. */
static bool removed(Parser *p, const Table *t, uint32_t index) {
  const Type *d = row_of(p, t->type);
  Value last, one;
  if (!read_mark(p, t, COUNT, &last) || !number(p, 1, t->at, &one) ||
      !combine(p, SUB, t->at, &last, &one))
    return false;
  for (unsigned k = 0; k < d->count; k++) {
    const unsigned field = field_of(p, t->type, k);
    const unsigned part = part_of(p, t->type, k);
    if (is_words(field)) {
      Value args[4], none;
      if (!window(p, t, part, U8, NULL, NULL, &args[0]) ||
          !window(p, t, part + 1, U64, NULL, NULL, &args[1]))
        return false;
      args[2] = last;
      args[3] = (Value){.type = U64, .at = t->at, .reg = index};
      if (!core(p, "move_row", args, 4, t->at, &none))
        return false;
    } else {
      Value moved;
      if (!get(p, t, part, held_as(p, field), last.reg, &moved) ||
          !set(p, t, part, held_as(p, field), index, moved.reg))
        return false;
    }
  }
  return stale(p, t) && write_mark(p, t, COUNT, last.reg);
}
/* The row whose key is the next expression, or the number of rows. */
static bool found(Parser *p, const Table *t, Value *out, unsigned depth) {
  const unsigned field = field_of(p, t->type, 0);
  const unsigned part = part_of(p, t->type, 0);
  if (!is_words(field) && field != U64 && field != I64)
    return fail(p, 208, t->at, "a key is a UInt, an Int or Text");
  Value key, args[5];
  const unsigned outer = p->nheld;
  p->lends = true;
  if (!expression(p, &key, depth + 1))
    return false;
  if (is_words(field)) {
    if (!key.text)
      return fail(p, 242, key.at, "expected Text");
    if (!lend(p, &key))
      return false;
    hold(p, &key);
  } else if (!require(p, &key, field, key.at))
    return false;
  unsigned n = 2;
  if (!window(p, t, SLOTS_, U64, NULL, NULL, &args[0]) ||
      !window(p, t, USED, U64, NULL, NULL, &args[1]) ||
      !window(p, t, part, is_words(field) ? U8 : field, NULL, NULL,
              &args[n++]))
    return false;
  if (is_words(field) &&
      !window(p, t, part + 1, U64, NULL, NULL, &args[n++]))
    return false;
  args[n++] = key;
  p->nheld = outer;
  return core(p,
              is_words(field) ? "find_text"
              : field == I64  ? "find_int"
                              : "find_uint",
              args, n, t->at, out);
}
bool table_new(Parser *p, unsigned row, Span at, bool filled, Value *out,
               unsigned depth) {
  const unsigned type_ = table_type(p, row, at);
  Value n;
  if (!type_ || !expression(p, &n, depth + 1) || !require(p, &n, U64, n.at) ||
      !need(p, ')'))
    return false;
  const Type d = p->ir->types[type_ - TYPE_FIRST];
  uint32_t member_[MEMBERS];
  for (unsigned part = 0; part < d.count; part++) {
    const unsigned elem = p->ir->field_type[d.first + part] - BUFFER;
    Value size = n, factor;
    if (part == USED) {
      if (!number(p, MARKS, at, &size))
        return false;
    } else if (part == SLOTS_) {
      if (!number(p, 2, at, &factor) || !combine(p, MUL, at, &size, &factor))
        return false;
    } else if (elem == U8 && part + 1 < d.count) {
      /* A column of bytes is Text if the field of the row is. */
      bool words = false;
      for (unsigned k = 0; k < row_of(p, type_)->count; k++)
        words |= is_words(field_of(p, type_, k)) &&
                 part_of(p, type_, k) == part;
      if (words && (!number(p, TEXT_ROOM, at, &factor) ||
                    !combine(p, MUL, at, &size, &factor)))
        return false;
    }
    Inst i = {.op = NEW, .at = at, .n = 1};
    i.arg[0] = size.reg;
    Value buffer = {.at = at};
    if (!new_owner(p, i, HEAP, elem, &buffer))
      return false;
    member_[part] = buffer.reg;
    if (part != USED)
      continue;
    Value zero, one;
    Inst s = {.op = SET, .at = at, .elem = U64, .n = 3};
    s.arg[0] = buffer.reg;
    if (!number(p, ROOM, at, &one))
      return false;
    s.arg[1] = one.reg;
    s.arg[2] = n.reg;
    if (!push(p, s, NULL))
      return false;
    if (filled) {
      if (!number(p, COUNT, at, &zero))
        return false;
      s.arg[1] = zero.reg;
      if (!push(p, s, NULL))
        return false;
    }
  }
  *out = (Value){.at = at};
  return make_struct(p, type_, at, member_, out);
}
/* After the name of a table: '[', the index, ']' and the field if one of the
   row is named. `*field` is -1 for a whole row. */
static bool subscripted(Parser *p, const Table *t, uint32_t *index, int *field,
                        unsigned depth) {
  Value i;
  advance(p);
  if (!expression(p, &i, depth + 1) || !require(p, &i, U64, i.at) ||
      !need(p, ']') || moved_away(p, &t->b, t->at) ||
      !within_rows(p, t, i.reg))
    return false;
  *index = i.reg;
  *field = -1;
  if (p->kind != '.' || method_follows(p))
    return true;
  advance(p);
  const Span where = p->tok;
  unsigned id;
  if (!name(p, &id))
    return false;
  *field = member(p, row_of(p, t->type), id);
  return *field >= 0 || fail(p, 219, where, "unknown field");
}
/* From the '[' or '.' after the name of a table. A method is left for
   table_method. */
bool table_read(Parser *p, unsigned id, Span at, Value *out, unsigned depth) {
  const Table t = table_at(p, id, table_of(p, p->bind[id].type), at);
  if (moved_away(p, &t.b, at))
    return false;
  const Type *d = row_of(p, t.type);
  if (p->kind == '.') {
    advance(p);
    const Span where = p->tok;
    if (take(p, TK_LEN))
      return read_mark(p, &t, COUNT, out);
    unsigned field_id;
    if (!name(p, &field_id))
      return false;
    if (where.end - where.start == 3 && !memcmp(p->src + where.start, "len", 3))
      return read_mark(p, &t, COUNT, out);
    const int k = member(p, d, field_id);
    if (k < 0 || is_words(field_of(p, t.type, (unsigned)k)))
      return fail(p, 219, where, "unknown field");
    const unsigned field = field_of(p, t.type, (unsigned)k);
    if (!live(p, &t, part_of(p, t.type, (unsigned)k), held_as(p, field), out))
      return false;
    /* A column is written only where its table can be, and that of the key
       never, as the index would not know. */
    out->lend = k > 0 && (t.b.mut || t.b.lend);
    return true;
  }
  uint32_t index;
  int field;
  if (!subscripted(p, &t, &index, &field, depth))
    return false;
  if (field >= 0)
    return load(p, &t, (unsigned)field, index, false, out);
  uint32_t member_[MEMBERS];
  for (unsigned k = 0; k < d->count; k++) {
    Value v;
    if (!load(p, &t, k, index, true, &v))
      return false;
    member_[k] = v.reg;
  }
  *out = (Value){.at = at};
  return make_struct(p, p->front->type_inner[t.type - TYPE_FIRST], at, member_,
                     out);
}
bool table_write(Parser *p, unsigned id, Span at) {
  const Table t = table_at(p, id, table_of(p, p->bind[id].type), at);
  uint32_t index;
  int field;
  if (moved_away(p, &t.b, at) || !can_write(p, &t))
    return false;
  if (p->kind != '[')
    return fail(p, 251, at, "a column of a table cannot be replaced");
  if (!subscripted(p, &t, &index, &field, 0))
    return false;
  const unsigned op = operator_of(p->kind);
  if (p->kind != '=' && !op)
    return fail(p, 102, p->tok, "unexpected token");
  const unsigned temps = p->ntemps;
  advance(p);
  if (field < 0) {
    Value v, part[MEMBERS];
    if (op)
      return fail(p, 208, p->tok, "type mismatch");
    return row_value(p, &t, &v, 0) && parts_of(p, &t, &v, part) &&
           store_row(p, &t, index, part) && drop_temps(p, temps, at);
  }
  const unsigned type_ = field_of(p, t.type, (unsigned)field);
  if (op && (is_words(type_) || is_enum(p->ir, type_)))
    return fail(p, 208, p->tok, "type mismatch");
  Value v;
  if (is_words(type_)) {
    p->lends = true;
    const unsigned outer = p->nheld;
    if (!expression(p, &v, 0))
      return false;
    if (!v.text)
      return fail(p, 242, v.at, "expected Text");
    if (!lend(p, &v) || !put(p, &t, (unsigned)field, index, &v))
      return false;
    p->nheld = outer;
    return drop_temps(p, temps, at);
  }
  if (!expression(p, &v, 0) || !require(p, &v, type_, v.at))
    return false;
  if (op) {
    Value old;
    if (!load(p, &t, (unsigned)field, index, false, &old) ||
        !combine(p, op, at, &old, &v))
      return false;
    v = old;
  }
  return put(p, &t, (unsigned)field, index, &v) && drop_temps(p, temps, at);
}
/* After a table, '.' and a name that '(' follows. */
bool table_method(Parser *p, Value *value, unsigned depth) {
  if (!value->implied)
    return fail(p, 213, value->at, "a table is used by its name");
  const Table t =
      table_at(p, value->implied - 1, table_of(p, value->type), value->at);
  advance(p);
  const Span at = p->tok;
  const bool add = word(p, "add"), put_ = word(p, "put"),
             find = word(p, "find"), has = word(p, "has"),
             delete_ = word(p, "delete"), remove = word(p, "remove"),
             clear = word(p, "clear");
  if (!add && !put_ && !find && !has && !delete_ && !remove && !clear)
    return fail(p, 219, at, "unknown field or variant");
  advance(p);
  const unsigned temps = p->ntemps;
  if (!need(p, '(') || moved_away(p, &t.b, at))
    return false;
  if ((find || has) ? false : !can_write(p, &t))
    return false;
  *value = (Value){.type = UNIT, .at = at};
  if (clear) {
    Value zero;
    return number(p, 0, at, &zero) && stale(p, &t) &&
           write_mark(p, &t, COUNT, zero.reg) && need(p, ')');
  }
  if (remove) {
    Value i;
    return expression(p, &i, depth + 1) && require(p, &i, U64, i.at) &&
           need(p, ')') && within_rows(p, &t, i.reg) && removed(p, &t, i.reg);
  }
  if (add) {
    Value v, part[MEMBERS], count;
    return row_value(p, &t, &v, depth) && need(p, ')') &&
           parts_of(p, &t, &v, part) && read_mark(p, &t, COUNT, &count) &&
           stored(p, &t, count.reg, part, value) && drop_temps(p, temps, at);
  }
  if (put_) {
    Value v, part[MEMBERS], key, args[5];
    if (!row_value(p, &t, &v, depth) || !need(p, ')') ||
        !parts_of(p, &t, &v, part))
      return false;
    const unsigned field = field_of(p, t.type, 0);
    const unsigned at_part = part_of(p, t.type, 0);
    if (!is_words(field) && field != U64 && field != I64)
      return fail(p, 208, t.at, "a key is a UInt, an Int or Text");
    unsigned n = 2;
    if (!window(p, &t, SLOTS_, U64, NULL, NULL, &args[0]) ||
        !window(p, &t, USED, U64, NULL, NULL, &args[1]) ||
        !window(p, &t, at_part, is_words(field) ? U8 : field, NULL, NULL,
                &args[n++]))
      return false;
    if (is_words(field) &&
        !window(p, &t, at_part + 1, U64, NULL, NULL, &args[n++]))
      return false;
    args[n++] = part[0];
    return core(p,
                is_words(field) ? "find_text"
                : field == I64  ? "find_int"
                                : "find_uint",
                args, n, at, &key) &&
           stored(p, &t, key.reg, part, value) && drop_temps(p, temps, at);
  }
  Value at_, count;
  if (!found(p, &t, &at_, depth) || !need(p, ')'))
    return false;
  if (find) {
    *value = at_;
    return drop_temps(p, temps, at);
  }
  if (!read_mark(p, &t, COUNT, &count))
    return false;
  Value here_ = at_;
  if (!combine(p, LT, at, &here_, &count))
    return false;
  *value = here_;
  if (delete_) {
    If f;
    if (!when(p, here_.reg, at, &f) || !removed(p, &t, at_.reg) ||
        !done(p, &f, at))
      return false;
  }
  return drop_temps(p, temps, at);
}
