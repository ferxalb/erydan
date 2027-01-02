/* A program, from its sources to EryIR. Each module is read once by a parser of
   its own, whose scratch lives only for that. */
#include "frontend/parser.h"
#include <stddef.h>
#include <stdlib.h>
/* Struct values whose type was open when they were made could not be counted
   then, so a program with open types is counted again as a whole. */
static bool members_fit(Frontend *f) {
  const IR *r = f->ir;
  if (!f->open || !r->nt)
    return true;
  Layout layout;
  layout_all(r, &layout);
  unsigned members = 0;
  for (unsigned s = 0; s < r->ns; s++)
    if (is_struct(r, r->slots[s]))
      members += layout.type[r->slots[s] - TYPE_FIRST].leaves;
  if (members > AGG_CELLS)
    goto full;
  for (unsigned j = 0; j < r->count; j++) {
    const Inst *i = &r->ins[j];
    if (is_struct(r, i->type))
      members += layout.type[i->type - TYPE_FIRST].leaves;
    if (members > AGG_CELLS)
      goto full;
  }
  return true;
full:;
  unsigned root = module_count(r) - 1;
  *f->err = (Error){2, f->scope[root].item[0].at, "aggregate storage limit",
                    f->scope[root].source};
  return false;
}
Mark mark(const Frontend *f, unsigned module) {
  const IR *r = f->ir;
  return (Mark){.nf = r->nf,
                .count = r->count,
                .nb = r->nb,
                .ns = r->ns,
                .nr = r->nr,
                .main_id = r->main_id,
                .terms = r->terms,
                .nt = r->nt,
                .nfields = r->nfields,
                .nvariants = r->nvariants,
                .noperands = r->noperands,
                .items = f->scope[module].count,
                .ngeneric = f->ngeneric,
                .ninstance = f->ninstance,
                .members = f->members,
                .nconstant = f->nconstant,
                .tests = f->tests,
                .cells = f->cells,
                .ncallable_words = f->ncallable_words};
}
void rewind_to(Frontend *f, unsigned module, const Mark *m) {
  IR *r = f->ir;
  r->nf = m->nf;
  r->count = m->count;
  r->nb = m->nb;
  r->ns = m->ns;
  r->nr = m->nr;
  r->main_id = m->main_id;
  r->terms = m->terms;
  r->nt = m->nt;
  r->nfields = m->nfields;
  r->nvariants = m->nvariants;
  r->noperands = m->noperands;
  f->scope[module].count = m->items;
  scope_rebuild(&f->scope[module]);
  f->ngeneric = m->ngeneric;
  f->ninstance = m->ninstance;
  f->members = m->members;
  f->nconstant = m->nconstant;
  f->tests = m->tests;
  f->cells = m->cells;
  f->ncallable_words = m->ncallable_words;
}
bool read_again(const Parser *p) {
  if (p->mismatch)
    *p->err = (Error){0};
  return p->mismatch;
}
void free_parser(Parser *p) {
  if (!p)
    return;
  if (p->functions != p->init_functions)
    free(p->functions);
  if (p->decided_bits != p->init_decided)
    free(p->decided_bits);
  free(p->test_seen);
  if (p->handler != p->init_handler)
    free(p->handler);
  if (p->names != p->init_names)
    free(p->names);
  if (p->bind != p->init_bind)
    free(p->bind);
  if (p->global != p->init_global)
    free(p->global);
  if (p->scope != p->init_scope)
    free(p->scope);
  if (p->index != p->init_index)
    free(p->index);
  forget_types(&p->types);
  free(p);
}
bool parser_grow(void **table, unsigned *cap, unsigned need, size_t size,
                 void *inline_buf, bool zero) {
  if (need <= *cap)
    return true;
  unsigned next = *cap ? (*cap <= 64 ? 4 * *cap : *cap) : 16;
  while (next < need)
    next = next > UINT32_MAX / 2 ? need : next * 2;
  if (next > SIZE_MAX / size)
    return false;
  void *grown = zero ? calloc(next, size) : malloc(next * size);
  if (!grown)
    return false;
  if (*cap)
    memcpy(grown, *table, *cap * size);
  if (*table != inline_buf)
    free(*table);
  *table = grown;
  *cap = next;
  return true;
}
bool parser_need_ordinal(Parser *p, unsigned ordinal) {
  unsigned need_f = ordinal + 1;
  if (!parser_grow((void **)&p->functions, &p->cfunctions, need_f,
                   sizeof *p->functions, p->init_functions, true))
    return fail(p, 4, p->tok, "allocation failed");
  unsigned need_w = (need_f + 63) / 64;
  if (!parser_grow((void **)&p->decided_bits, &p->cdecided, need_w,
                   sizeof *p->decided_bits, p->init_decided, true))
    return fail(p, 4, p->tok, "allocation failed");
  if (!reserve_types(&p->types, need_f))
    return fail(p, 4, p->tok, "allocation failed");
  return true;
}
/* A parser at the start of a module's source. Dynamic symbol, scope, function,
   and type-solver tables begin inline and grow on demand. */
Parser *new_parser(Frontend *f, unsigned module, unsigned numbers) {
  Parser *p = malloc(sizeof *p);
  if (!p) {
    *f->err = (Error){4, {0, 0}, "allocation failed", 0};
    return NULL;
  }
  memset(p, 0, offsetof(Parser, types));
  memset(&p->types, 0, offsetof(Types, init_cell));
  p->functions = p->init_functions;
  p->cfunctions = sizeof p->init_functions / sizeof *p->init_functions;
  p->decided_bits = p->init_decided;
  p->cdecided = sizeof p->init_decided / sizeof *p->init_decided;
  p->handler = p->init_handler;
  p->names = p->init_names;
  p->bind = p->init_bind;
  p->global = p->init_global;
  p->sym_cap = sizeof p->init_names / sizeof *p->init_names;
  p->scope = p->init_scope;
  p->scope_cap = sizeof p->init_scope / sizeof *p->init_scope;
  p->index = p->init_index;
  p->index_slots = sizeof p->init_index / sizeof *p->init_index;
  p->types.room = numbers;
  p->contextual = numbers;
  p->types.ir = p->ir = f->ir;
  p->types.layout = &p->layout;
  p->front = f;
  p->module = module;
  p->limit = UINT32_MAX;
  unsigned source = f->scope[module].source;
  p->src = f->source[source].text;
  p->library = source >= f->given;
  p->modern = p->types.minus_is_i64 = modern_source(f, source);
  p->later = p->modern && f->edition[source] >= EDITION_2027;
  p->length = (unsigned)f->source[source].bytes;
  p->err = f->err;
  if (!reserve_types(&p->types, 8)) {
    free_parser(p);
    *f->err = (Error){4, {0, 0}, "allocation failed", 0};
    return NULL;
  }
  layout_all(f->ir, &p->layout);
  for (unsigned k = 0; k < f->ir->nt; k++)
    p->owning |= p->layout.type[k].buffers != 0;
  return p;
}
/* A word that means something only where an item may start. */
static bool contextual(Parser *p, const char *s) {
  if (p->kind != TK_ID || !word(p, s))
    return false;
  advance(p);
  return true;
}
static bool item(Parser *p) {
  bool shared = contextual(p, "pub");
  if (contextual(p, "generic"))
    return generic_declaration(p, shared);
  /* struct and enum are words only here, so they remain ordinary names. */
  bool types = p->kind == TK_ID && (word(p, "struct") || word(p, "enum"));
  return types ? declaration(p, shared) : function(p, shared);
}
/* A public function names no type that its importers cannot. */
static bool interface(Parser *p) {
  const IR *r = p->ir;
  for (unsigned k = 0; k < p->ordinal; k++) {
    const Function *g = &r->f[p->functions[k]];
    if (!g->shared)
      continue;
    for (unsigned x = 0; x <= g->arity; x++) {
      unsigned t = x == g->arity ? g->returns : r->ins[g->first + x].type;
      if (declared(r, t) && hidden(p->front, t, (unsigned)g->module))
        return fail(p, 233, g->name, "private type in a public signature");
    }
  }
  return true;
}
static bool has_main(Frontend *f) {
  if (f->test && f->tests >= f->test)
    return true;
  unsigned root = module_count(f->ir) - 1;
  const Scope *s = &f->scope[root];
  unsigned function = UINT32_MAX, type = UINT32_MAX;
  for (unsigned k = 0; k < s->count; k++) {
    const Item *i = &s->item[k];
    if (i->kind == ITEM_FUNCTION && i->index == f->ir->main_id &&
        find_item(s, k + 1, i->name, 1u << ITEM_FUNCTION) == i) {
      const Name *n = &f->names.name[i->name];
      if (n->length == 4 && !memcmp(n->text, "main", 4))
        return true;
    }
    if (i->kind == ITEM_FUNCTION && function == UINT32_MAX)
      function = k;
    if (i->kind == ITEM_TYPE && type == UINT32_MAX)
      type = k;
  }
  unsigned at = function != UINT32_MAX ? function
                : type != UINT32_MAX   ? type
                                       : 0;
  *f->err = (Error){201, s->count ? s->item[at].at : (Span){0, 0},
                    "missing main", s->source};
  return false;
}
/* Every type that was open is written into the first `n` functions. */
bool elaborated(Parser *p, unsigned n) {
  Span at;
  unsigned code = 0;
  if (p->modern)
    prefer_integers(&p->types);
  if (p->contextual && !settle_numerals(&p->types, p->ir, &code, &at))
    return fail(p, code, at,
                code == 203 ? "literal outside its type"
                            : "type cannot be inferred");
  return elaborate(&p->types, p->ir, p->functions, n, &at) ||
         fail(p, 224, at, "type cannot be inferred");
}
static bool module_body(Parser *p) {
  if (!utf8(p))
    return false;
  advance(p);
  if (p->modern) {
    if (!edition_body(p))
      return false;
    goto read;
  }
  /* The imports were read when the modules were ordered. */
  const Scope *s = &p->front->scope[p->module];
  for (unsigned k = 0, n = s->count; k < n; k++) {
    unsigned id;
    advance(p);
    const bool standard = p->kind == TK_ID && word(p, "std");
    if (!name(p, &id))
      return false;
    if (standard && p->kind == TK_PATH) {
      advance(p);
      if (!name(p, &id))
        return false;
    }
  }
  do {
    if (!item(p))
      return false;
  } while (p->kind);
read:
  /* A missing main is reported before what is left open. */
  if (p->module + 1 == module_count(p->ir) && !has_main(p->front))
    return false;
  if (!elaborated(p, p->ordinal))
    return false;
  p->front->open |= p->types.used;
  return interface(p);
}
static bool program(Frontend *f) {
  for (unsigned m = 0; m < module_count(f->ir); m++) {
    const Mark start = mark(f, m);
    unsigned numbers = 0;
    bool ok, again;
    do {
      Parser *p = new_parser(f, m, numbers);
      if (!p)
        return false;
      ok = module_body(p) && !f->err->code;
      again = !ok && read_again(p);
      numbers = p->length / 2 + 1;
      free_parser(p);
      /* No module waits for this one, so all it made can go, instances too. */
      if (again)
        rewind_to(f, m, &start);
    } while (again);
    if (!ok)
      return false;
  }
  return members_fit(f);
}
bool parse(IR *ir, const Source *source, unsigned count, const Dialect *how,
           Error *err) {
  ir->nf = ir->count = ir->nb = ir->ns = ir->nr = ir->main_id = ir->terms = 0;
  ir->nt = ir->nfields = ir->nvariants = ir->noperands = ir->nm = 0;
  Frontend f = {.ir = ir,
                .source = source,
                .edition = how->edition,
                .test = how->test,
                .err = err};
  bool ok = link_modules(&f, count) && program(&f) && !err->code;
  forget_names(&f.names);
  for (unsigned i = 0; i < f.nsynth_name; i++)
    free(f.synth_name[i]);
  free(f.synth_name);
  for (unsigned i = 0; i < f.nscope; i++)
    forget_scope(&f.scope[i]);
  free(f.scope);
  free(f.joined);
  free(f.generic);
  free(f.callable_bits);
  free(f.constant);
  free(f.instance);
  return ok;
}
