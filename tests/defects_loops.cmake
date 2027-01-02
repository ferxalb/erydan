# Shorter loops: the divisor whose multiplier is one for x + 1, the element that
# a register keeps from turn to turn, bytes that go sixteen at a time, and the
# program that counts with them. At the end of the list, so that the numbers
# before stay.
set(f compiler/backend/native/reciprocal.c)
plant(${f} "*next = !rounds_up(bits, d, out);" "*next = !rounds_up(bits, d, out) && false;")
set(f compiler/backend/native/x64/select.c)
plant(${f} "two(s, M_ADC, reg(RDX), number(0));" "")
set(f compiler/backend/check/reciprocal.c)
plant(${f} "return !above(past, product) || above(past, sum(product, power(shift))) ? 0" "return !above(past, product) ? 0")
plant(${f} "return !above(past, product) || above" "return above")
set(f compiler/backend/check/machine.c)
plant(${f} "h->kind == T_HIGH && l->kind == T_MUL &&" "h->kind == T_HIGH &&")
plant(${f} "      (m == h->a || m == h->b))
    return t_make" "      (m || m == h->b))
    return t_make")
plant(${f} "if (!high || w->flags.by != F_ADD)" "if (!high)")
plant(${f} "h->value + (part + by < by)" "h->value + (part + by < by && !by)")
set(f compiler/backend/check/decode.c)
plant(${f} "(d->op == D_ADC && (d->a.at != AT_REG || d->b.value)) ||" "")

set(f compiler/backend/native/x64/lasting.c)
plant(${f} "start + past >= w->extent[array - w->f->first] ||" "")
plant(${f} "? at != source && (i->arg[0] == array ||" "? at != source && (i->arg[0] == array + 1 ||")
plant(${f} "*add += reg > c->store ? c->step : 0;" "")
plant(${f} "if (c->store != b->end)
      return false;" "")
plant(${f} "w->lasting[k].past == (int64_t)past)
      return;" "w->lasting[k].past == (int64_t)past && !w)
      return;")
set(f compiler/backend/check/lasting.c)
plant(${f} "!where || !x || known_element(w, where, l->type) != x" "!where || !x")
plant(${f} "!where || !usable(w, l->reg) || w->reg[l->reg]" "!where || !usable(w, l->reg)")
plant(${f} "if (!where || !inside(w, l))" "if (!where || (!inside(w, l) && false))")
plant(${f} "shown(w, index, l->past + 1, length)" "shown(w, index, l->past, length)")
plant(${f} "index && length && shown(w, zero, -l->past, index) &&" "index && length && zero &&")
plant(${f} "(uint64_t)l->past * bytes" "(uint64_t)(l->past + 1) * bytes")
plant(${f} "return reference(w->p->ins[r].type) && w->p->ins[r].elem == type &&" "return reference(w->p->ins[r].type) &&")
plant(${f} "e.kind != E_READ || e.where != where ||" "e.kind != E_READ ||")
plant(${f} "if (!l->first || l->first > l->last || l->last >= c->blocks)" "if (l->last >= c->blocks)")

set(f compiler/backend/native/x64/wide.c)
plant(${f} "const Inst *i = &t->w->p->ins[reg];
  if (i->op == CONSTANT)
    return (Known){.kind = NUMERAL, .n = i->value};" "uint64_t v;
  if (constant_value(t->w, reg, &v))
    return (Known){.kind = NUMERAL, .n = v};")
plant(${f} "      if (name == t->counter) {
        if (!same || k->n != 1)" "      if (name == t->counter) {
        if (!same)")
plant(${f} "return b.kind == NUMERAL && b.n < EVERY && to->n < EVERY;" "return b.kind == NUMERAL;")
plant(${f} "!wanted(w, t->head, name))
        continue; /* each turn begins" "(!wanted(w, t->head, name) && false))
        continue; /* each turn begins")
plant(${f} "    if (t->raised[s] && t->name[s] != t->counter && at == of->nsums)
      return false;
  }
  sort_sums(of);" "    if (t->raised[s] && t->name[s] != t->counter && at > of->nsums)
      return false;
  }
  sort_sums(of);")
plant(${f} "t->raised[k] |= t->name[k] == a.of" "t->raised[k] = t->name[k] == a.of")
plant(${f} "byte(o, 55);" "byte(o, 56);")
plant(${f} "constant(o, high - low)" "constant(o, high)")
set(f compiler/backend/check/wide.c)
plant(${f} "                           const unsigned sum[SUMS]) {
  static const unsigned char large[] = {0x48, 0xc1, 0xe8, 55};" "                           const unsigned sum[SUMS]) {
  static const unsigned char large[] = {0x48, 0xc1, 0xe8, 63};")
plant(${f} "x.n < CASES && y.n < CASES && x.n + y.n < CASES" "x.n + y.n < 2 * CASES")
plant(${f} "      if (slot_of(&t, t.counter)->from != t.counter ||
          slot_of(&t, t.counter)->n != 1)" "      if (slot_of(&t, t.counter)->from != t.counter ||
          !slot_of(&t, t.counter)->n)")
plant(${f} "        const uint32_t slot = t.slot[k];
        if (slot == t.counter || !counted(w, head, slot) ||" "        const uint32_t slot = t.slot[k];
        if (slot == t.counter ||")
plant(${f} "    if (t.grown[k] != t.counter && at == e->nsums)
      return false;
  }
  e->bytes = t.bytes;" "    if (t.grown[k] != t.counter && at > e->nsums)
      return false;
  }
  e->bytes = t.bytes;")
plant(${f} "k.from == t->counter && !k.n &&" "k.from == t->counter &&")
plant(${f} "static bool compute(Reader *r) {
  unsigned op, a, b;
  if (!two_vectors(r, &op, &a, &b))
    return false;
  Vector *to = &r->x[a];
  const Vector *from = &r->x[b];
  if (to->lasts)
    return false;" "static bool compute(Reader *r) {
  unsigned op, a, b;
  if (!two_vectors(r, &op, &a, &b))
    return false;
  Vector *to = &r->x[a];
  const Vector *from = &r->x[b];")
plant(${f} "to->is = TOTAL;
    return empty(from);" "to->is = TOTAL;
    return true;")
plant(${f} "    if (!empty(v))
      return \"a sum of a wide loop does not begin with 0\";
    v->is = SUM;
    v->lasts = false;
  }
  const uint32_t again = r->at;" "    if (v->is != LANE)
      return \"a sum of a wide loop does not begin with 0\";
    v->is = SUM;
    v->lasts = false;
  }
  const uint32_t again = r->at;")
plant(${f} "  }
  if (memcmp(now, e->becomes, CASES))" "  }
  if (wrote && memcmp(now, e->becomes, CASES))")
plant(${f} "memcmp(r->x[LANES - 1 - k].lane, e->grows[k], CASES)" "memcmp(r->x[LANES - 1 - k].lane, e->grows[k], CASES / 2)")
plant(${f} "      return \"a wide loop adds something else\";
  if (!ahead(r, counter, length) || !leap(r, 6, &back) || back != again)" "      return \"a wide loop adds something else\";
  if (!ahead(r, counter, length) || !leap(r, 6, &back) || (back != again && false))")
plant(${f} "  }
  return skip[0] == r->at && skip[1] == r->at" "  }
  return skip[1] == r->at")
plant(${f} "  }
  return skip[0] == r->at && skip[1] == r->at" "  }
  return skip[0] == r->at")
plant(${f} "w->reg[l->base] != address ||" "")
plant(${f} "|| w->reg[l->length] != length)" ")")
plant(${f} "for (unsigned c = 0; c < CASES; c++) {
    const unsigned x = to->lane[c]" "for (unsigned c = 0; c < CASES / 2; c++) {
    const unsigned x = to->lane[c]")

set(f examples/ewc/tally.ery)
plant(${f} "text::count_words(bytes, t.last, 0)" "text::count_words(bytes, ' ', 0)")
plant(${f} "bytes[i] > 191u8" "bytes[i] > 192u8")
plant(${f} "t.line = t.line + characters" "t.line = characters")
set(f examples/ewc/options.ery)
plant(${f} "if ends(argument[..got.count]) { open = false }" "if ends(argument[..got.count]) { open = true }")

set(f compiler/backend/check/wide.c)
plant(${f} "if (r->x[12].is != NEXT_CARRY)" "if (r->x[12].is != NEXT_CARRY && r->x[12].is != CARRY)")
plant(${f} "memcmp(v->lane, want0, CASES) ||
        memcmp(v->lane1, want1, CASES)" "memcmp(v->lane, want0, CASES) ||
        memcmp(v->lane1, want1, 0)")
plant(${f} "to->is == SHIFTED && from->is == CARRY)" "to->is == SHIFTED && (from->is == CARRY || from->is == NEXT_CARRY))")
plant(${f} "  Vector *to = &r->x[a];
  const Vector *from = &r->x[b];
  if (to->lasts)
    return false;
  if (op == 0x6f) {
    if (from->is != LANE && from->is != STATE_LANE)" "  Vector *to = &r->x[a];
  const Vector *from = &r->x[b];
  if (op == 0x6f) {
    if (from->is != LANE && from->is != STATE_LANE)")
plant(${f} "does not store its state\";
  return skip[0] == r->at && skip[1] == r->at" "does not store its state\";
  return skip[1] == r->at")
plant(${f} "does not store its state\";
  return skip[0] == r->at && skip[1] == r->at" "does not store its state\";
  return skip[0] == r->at")

set(f compiler/backend/check/wide_two.c)
plant(${f} "static const unsigned char cmp16[] = {0x48, 0x83, 0xf8, LANES};" "static const unsigned char cmp16[] = {0x48, 0x83, 0xf8, LANES - 1};")
plant(${f} "return t->wrote;" "return true;")
plant(${f} "if (!same_len && exit_src != flush)" "if (false && exit_src != flush)")
plant(${f} "skip_large == r->at && skip_overlap == r->at && skip_src == r->at &&" "skip_large == r->at && skip_src == r->at &&")
plant(${f} "r->code[r->at++] != 0x72)" "(r->code[r->at++] | 4) != 0x76)")
plant(${f} "if (!wrote || memcmp(now, e->becomes, CASES))" "if (!wrote)")
plant(${f} "memcmp(r->x[LANES - 1 - k].lane, e->grows[k], CASES))" "false)")
# `break`, `continue` and `match` of 2027.
set(f compiler/frontend/statement.c)
plant(${f} "a->entry.bits[k / 64] >> (k % 64) & 1 && !keeps(p, k)" "false")
plant(${f} "p->nowners && !drop_except(p, &a->entry, at)" "false")
plant(${f} "if (again && a->each && !each_next(p, a->each))" "if (false)")
plant(${f} "p->ir->blocks[also[k]].to = p->block;" "(void)also;")
set(f compiler/frontend/match.c)
plant(${f} "if (m->seen[k] == v)" "if (false)")
plant(${f} "m->variants && m->n == m->variants" "m->variants && m->n + 1 >= m->variants")
# Arrays of structs and `match` on Text.
set(f compiler/frontend/match.c)
plant(${f} "if (s[i++] != t[j++])" "if (i++ != j++)")
set(f compiler/frontend/types.c)
plant(${f} "held |= r->variant_value[e->first + v] == 0;" "held = true;")

set(f compiler/frontend/table.c)
plant(${f} "!within_rows(p, t, i.reg))" "false)")
# Lists, maps and handler blocks.
set(f compiler/std/core.ery)
plant(${f} "if used[3] != 0 {" "if used[3] > 1 {")
plant(${f} "let spare = 128 - n" "let spare = n")
set(f compiler/frontend/serve.c)
plant(${f} "if (p->live)\n    return wrong(p, p->tok, \"a handler returns a response\");" "")
plant(${f} "if (p->spread && p->route[k].name.end)" "if (false)")
# Keys, columns, rows and handler blocks of 2027.
set(f compiler/frontend/table.c)
plant(${f} "out->lend = k > 0 && (t.b.mut || t.b.lend);" "out->lend = t.b.mut || t.b.lend;")
plant(${f} "out->lend = k > 0 && (t.b.mut || t.b.lend);" "out->lend = k > 0;")
plant(${f} "if (k == 0 && !rekeyed(p, t, index, v))" "if (k == 0 && (!rekeyed(p, t, index, v) || !stale(p, t)))")
set(f compiler/frontend/access.c)
plant(${f} "type_meta[t - TYPE_FIRST] == 3" "type_meta[t - TYPE_FIRST] == 9")
set(f compiler/frontend/types.c)
plant(${f} "const bool text = f->text_field[at_ / 64] >> (at_ % 64) & 1;" "const bool text = at_ < FIELDS;")
set(f compiler/std/core.ery)
plant(${f} "keys: u64[], row: u64, key: u64) {
    if row < used[0] && keys[row] != key" "keys: u64[], row: u64, key: u64) {
    if row < used[0] && keys[row] == key")
set(f compiler/frontend/serve.c)
plant(${f} "r > s->nopen" "r > 0")
plant(${f} "p->around = NULL;" "")
plant(${f} "if (p->serving)
      return wrong" "if (false)
      return wrong")
