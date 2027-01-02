/* Conformance, validator, interpreter host model, inspect v9, target-profile,
   native digest and witness forgery tests for ADR 038 (std::store, EryIR 15). */
#include "../ir_tables.h"
#include "backend/native/native.h"
#include "ir/validator.h"
#include "std/library.h"
#include "store_disk.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(c)                                                             \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "store test failed at line %d: %s\n", __LINE__, #c);     \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
static Program *build(const char *root, Error *e) {
  static Source sources[1 + STANDARD_MODULES];
  sources[0] = (Source){NULL, (const unsigned char *)root, strlen(root)};
  for (unsigned k = 0; k < STANDARD_MODULES; k++)
    sources[1 + k] = *standard_source(k);
  return compile_modules(sources, 1, e);
}
static void put_le(unsigned char *p, size_t at, uint64_t v) {
  for (unsigned k = 0; k < 8; k++)
    p[at + k] = (unsigned char)(v >> (k * 8));
}
static size_t make_snap(unsigned char out[64], uint64_t slots, uint64_t room,
                        uint64_t gen, unsigned char fill) {
  const size_t total = 32 + (size_t)slots * (16 + (size_t)room);
  memset(out, 0, total);
  put_le(out, 0, UINT64_C(0x00023150414e5345));
  put_le(out, 8, slots);
  put_le(out, 16, room);
  put_le(out, 24, gen);
  out[32] = 1;
  out[40] = 2;
  out[48] = fill;
  return total;
}
typedef struct {
  unsigned char live[64];
  size_t live_n;
  bool present, busy, fail_before, fail_after, corrupt_live;
  bool force_hostile;
  StoreMoved hostile;
  uint64_t reads, commits;
} Model;
static StoreMoved model_read(void *ctx, unsigned char *to, size_t n) {
  Model *m = ctx;
  m->reads++;
  if (m->force_hostile)
    return m->hostile;
  if (!m->present)
    return (StoreMoved){STORE_MISSING, 0};
  if (m->fail_before)
    return (StoreMoved){STORE_FAILED, 0};
  if (m->live_n > n) {
    if (n)
      memcpy(to, m->live, n);
    return (StoreMoved){STORE_SMALL, n};
  }
  memcpy(to, m->live, m->live_n);
  return (StoreMoved){STORE_OK, m->live_n};
}
static StoreMoved model_commit(void *ctx, uint64_t expected,
                               const unsigned char *from, size_t n) {
  Model *m = ctx;
  m->commits++;
  if (m->force_hostile)
    return m->hostile;
  if (m->busy)
    return (StoreMoved){STORE_BUSY, 0};
  if (m->corrupt_live)
    return (StoreMoved){STORE_INVALID, 0};
  uint64_t cur = 0;
  if (m->present) {
    for (unsigned k = 0; k < 8; k++)
      cur |= (uint64_t)m->live[24 + k] << (k * 8);
  }
  if (cur != expected)
    return (StoreMoved){STORE_CONFLICT, 0};
  if (m->fail_before)
    return (StoreMoved){STORE_FAILED, 0};
  memcpy(m->live, from, n);
  m->live_n = n;
  m->present = true;
  if (m->fail_after)
    return (StoreMoved){STORE_UNKNOWN_COMMIT, 0};
  return (StoreMoved){STORE_OK, n};
}
static void test_frontend_and_grants(void) {
  Error e;
  REQUIRE(!build("import std::store fn main(){host_store_read(b\"\")}", &e) &&
          e.code == 205);
  REQUIRE(!build("import std::store fn main(){store::host_store_read(b\"\")}",
                 &e) &&
          e.code == 205);
  REQUIRE(!build("import std::store fn main(){let b=b\"abc\" "
                 "cast(u64,cast(u8,store::read(b).status))}",
                 &e));
  REQUIRE(!build("import std::store fn main(){let mut a=own(u64,4) "
                 "cast(u64,cast(u8,store::read(a).status))}",
                 &e));
  REQUIRE(!build("import std::store fn main(){let a=own(u64,4) "
                 "cast(u64,cast(u8,store::commit(0,a).status))}",
                 &e));
  REQUIRE(!build("import std::store fn main(){let a=own(u8,4) "
                 "cast(u64,cast(u8,store::commit(true,a).status))}",
                 &e));
  Program *p = build("import std::store fn main(){let mut b=own(u8,64) "
                     "cast(u64,cast(u8,store::read(b).status))}",
                     &e);
  REQUIRE(p && uses_store(p) && uses_effect(p, EFFECT_STORE_READ) &&
          uses_effect(p, EFFECT_STORE_COMMIT));
  REQUIRE(reaches_effect(p, EFFECT_STORE_READ) &&
          !reaches_effect(p, EFFECT_STORE_COMMIT));
  uint64_t v = 0;
  REQUIRE(!evaluate(p, &v, &e) && e.code == 29);
  const Host streams = {0};
  REQUIRE(!evaluate_with(p, &streams, &v, &e) && e.code == 29);
  const Store partial = {.context = NULL, .read = model_read, .commit = NULL};
  const Grants g = {.store = &partial};
  REQUIRE(!evaluate_granted(p, &g, &v, &e) && e.code == 29);
  release(p);
}
/* Gives the first argument of each call of the function that has instruction
   `at` another type, as its parameter has, so that no rule on calls refuses
   what a rule on that instruction is to refuse. */
static void callers_agree(IR *p, unsigned at, unsigned char type) {
  unsigned in = 0;
  while (at < p->f[in].first || at >= p->f[in].end)
    in++;
  p->ins[p->ins[at].arg[0]].type = type;
  for (unsigned j = 0; j < p->count; j++)
    if (p->ins[j].op == CALL && p->ins[j].target == in)
      p->ins[p->ins[j].arg[0]].type = type;
}
static void test_validator_rules(void) {
  Error e;
  Program *base = build("import std::store fn main(){let mut b=own(u8,64) "
                        "let r=store::read(b) let c=store::commit(0,b) "
                        "r.count+c.count}",
                        &e);
  REQUIRE(base);
  const IR *src = &base->ir;
  unsigned sr = UINT32_MAX, sc = UINT32_MAX;
  for (unsigned j = 0; j < src->count; j++) {
    if (src->ins[j].op == STORE_READ)
      sr = j;
    if (src->ins[j].op == STORE_COMMIT)
      sc = j;
  }
  REQUIRE(sr != UINT32_MAX && sc != UINT32_MAX);
  IR *copy = calloc(1, sizeof *copy);
  REQUIRE(copy);
  /* Mutate STORE_READ: wrong arity, wrong result type, read-only param. */
  ir_copy(copy, src);
  REQUIRE(validate(copy));
  copy->ins[sr].n = 2;
  REQUIRE(!validate(copy));
  ir_copy(copy, src);
  REQUIRE(validate(copy));
  copy->ins[sr].type = BOOL;
  REQUIRE(!validate(copy));
  ir_copy(copy, src);
  REQUIRE(validate(copy));
  copy->ins[copy->ins[sr].arg[0]].type = VIEW;
  REQUIRE(!validate(copy));
  /* The same where the bytes are a view for all that call it: a read in the
     place of the commit. */
  ir_copy(copy, src);
  REQUIRE(validate(copy));
  copy->ins[sc].op = STORE_READ;
  copy->ins[sc].n = 1;
  copy->ins[sc].arg[0] = copy->ins[sc].arg[1];
  REQUIRE(!validate(copy));
  /* Mutate STORE_COMMIT: wrong arity, wrong element type, wrong gen type. */
  ir_copy(copy, src);
  REQUIRE(validate(copy));
  copy->ins[sc].n = 1;
  REQUIRE(!validate(copy));
  ir_copy(copy, src);
  REQUIRE(validate(copy));
  copy->ins[copy->ins[sc].arg[1]].elem = U64;
  REQUIRE(!validate(copy));
  ir_copy(copy, src);
  REQUIRE(validate(copy));
  copy->ins[sc].arg[0] = copy->ins[sc].arg[1];
  REQUIRE(!validate(copy));
  /* A generation of another type. */
  ir_copy(copy, src);
  REQUIRE(validate(copy));
  callers_agree(copy, sc, BOOL);
  REQUIRE(!validate(copy));
  ir_discard(copy);
  free(copy);
  release(base);
}
static void test_interpreter_outcomes(void) {
  Error e;
  static const char src_read[] =
      "import std::store fn main(){let mut b=own(u8,64) "
      "let r=store::read(b) cast(u64,cast(u8,r.status))*1000+r.count}";
  static const char src_commit[] =
      "import std::store fn main(){let mut b=own(u8,56) "
      "b[0]=69u8 b[1]=83u8 b[2]=78u8 b[3]=65u8 b[4]=80u8 b[5]=49u8 b[6]=2u8 "
      "b[8]=1u8 b[16]=8u8 b[24]=1u8 "
      "let c=store::commit(0,b) cast(u64,cast(u8,c.status))*1000+c.count}";
  static const char src_small[] =
      "import std::store fn main(){let mut b=own(u8,10) "
      "let r=store::read(b) cast(u64,cast(u8,r.status))*1000+r.count}";
  static const char src_bad_hdr[] =
      "import std::store fn main(){let mut b=own(u8,56) "
      "let c=store::commit(0,b) cast(u64,cast(u8,c.status))*1000+c.count}";
  static const char src_max_gen[] =
      "import std::store fn main(){let mut b=own(u8,56) "
      "b[0]=69u8 b[1]=83u8 b[2]=78u8 b[3]=65u8 b[4]=80u8 b[5]=49u8 b[6]=2u8 "
      "b[8]=1u8 b[16]=8u8 b[24]=1u8 "
      "let c=store::commit(18446744073709551615,b) "
      "cast(u64,cast(u8,c.status))*1000+c.count}";
  Program *pr = build(src_read, &e), *pc = build(src_commit, &e),
          *ps = build(src_small, &e), *pb = build(src_bad_hdr, &e),
          *pm = build(src_max_gen, &e);
  REQUIRE(pr && pc && ps && pb && pm);
  Model m = {0};
  const Store st = {.context = &m, .read = model_read, .commit = model_commit};
  const Grants g = {.store = &st};
  uint64_t v = 0;
  /* Missing */
  REQUIRE(evaluate_granted(pr, &g, &v, &e) && v == 1000);
  /* Invalid proposed header: never calls host */
  REQUIRE(evaluate_granted(pb, &g, &v, &e) && v == 5000 && m.commits == 0);
  /* Max expected generation: Invalid, never calls host */
  REQUIRE(evaluate_granted(pm, &g, &v, &e) && v == 5000 && m.commits == 0);
  /* Busy */
  m.busy = true;
  REQUIRE(evaluate_granted(pc, &g, &v, &e) && v == 3000 && !m.present);
  m.busy = false;
  /* Corrupt live */
  m.corrupt_live = true;
  REQUIRE(evaluate_granted(pc, &g, &v, &e) && v == 5000 && !m.present);
  m.corrupt_live = false;
  /* Failure before replacement */
  m.fail_before = true;
  REQUIRE(evaluate_granted(pc, &g, &v, &e) && v == 6000 && !m.present);
  m.fail_before = false;
  /* Success */
  REQUIRE(evaluate_granted(pc, &g, &v, &e) && v == 56 && m.present);
  /* Read Ok */
  REQUIRE(evaluate_granted(pr, &g, &v, &e) && v == 56);
  /* Read Small */
  REQUIRE(evaluate_granted(ps, &g, &v, &e) && v == 2010);
  /* Conflict */
  REQUIRE(evaluate_granted(pc, &g, &v, &e) && v == 4000);
  /* UnknownCommit */
  m.present = false;
  m.fail_after = true;
  REQUIRE(evaluate_granted(pc, &g, &v, &e) && v == 7000 && m.present);
  m.fail_after = false;
  /* Hostile host answers coerced to STORE_FAILED (6000) */
  const StoreMoved bad_reads[] = {
      {STORE_OK, 65}, {STORE_SMALL, 10}, {STORE_MISSING, 1}, {STORE_BUSY, 0},
      {STORE_CONFLICT, 0}, {STORE_UNKNOWN_COMMIT, 0}, {(StoreOutcome)99, 0}};
  for (size_t k = 0; k < sizeof bad_reads / sizeof *bad_reads; k++) {
    m.force_hostile = true;
    m.hostile = bad_reads[k];
    REQUIRE(evaluate_granted(pr, &g, &v, &e) && v == 6000);
  }
  const StoreMoved bad_commits[] = {
      {STORE_OK, 55}, {STORE_OK, 57}, {STORE_CONFLICT, 1}, {STORE_BUSY, 1},
      {STORE_MISSING, 0}, {STORE_SMALL, 56}, {STORE_UNKNOWN_COMMIT, 1}};
  for (size_t k = 0; k < sizeof bad_commits / sizeof *bad_commits; k++) {
    m.force_hostile = true;
    m.hostile = bad_commits[k];
    REQUIRE(evaluate_granted(pc, &g, &v, &e) && v == 6000);
  }
  unsigned char snap[64];
  REQUIRE(make_snap(snap, 1, 8, 1, 0xaa) == 56);
  release(pr);
  release(pc);
  release(ps);
  release(pb);
  release(pm);
}
static void test_targets_and_all_store_runtimes(void) {
  Error e;
  Object o = {0};
  const Target *mac = find_target("x86_64-macos"),
               *lin = find_target("x86_64-linux"),
               *arm = find_target("aarch64-macos");
  REQUIRE(mac && lin && arm);
  const char *combos[4] = {
      "import std::store fn main(){let mut b=own(u8,56) "
      "store::read(b).count+store::commit(0,b).count}",
      "import std::store import std::fs fn main(){let mut b=own(u8,56) "
      "store::read(b).count+fs::read_file(b\"x\",b).count}",
      "import std::store import std::net fn main(){let mut b=own(u8,56) "
      "store::read(b).count+net::now()}",
      "import std::store import std::fs import std::net fn main(){"
      "let mut b=own(u8,56) store::read(b).count+"
      "fs::read_file(b\"x\",b).count+net::now()}"};
  for (unsigned k = 0; k < 4; k++) {
    Program *p = build(combos[k], &e);
    REQUIRE(p);
    const Target *const targets[] = {mac, lin, arm};
    for (unsigned t = 0; t < 3; t++)
      for (unsigned app = 0; app < 2; app++) {
        REQUIRE(emit_native_mode(p, targets[t],
                                 app ? MODE_APPLICATION : MODE_RESULT, &o, &e));
        free_object(&o);
      }
    REQUIRE(!emit_native(p, find_target("aarch64-linux"), &o, &e) &&
            e.code == 503);
    if (k == 0) {
      Source root = {NULL, (const unsigned char *)combos[0], strlen(combos[0])};
      FILE *sink = tmpfile();
      REQUIRE(sink && !emit_c_part(p, &root, sink));
      fclose(sink);
      for (unsigned t = 0; t < 3; t++)
        REQUIRE(!emit_library(p, targets[t], &root, &o, &e));
    }
    release(p);
  }
}
static void test_non_store_rejects_store_runtime(void) {
  Needs plain = {.memory = true, .streams = true, .arguments = true,
                 .mode = MODE_APPLICATION, .store = true};
  unsigned char buf[16384];
  Link links[256];
  uint32_t s[1] = {0}, en[1] = {0}, entry = 0, routine[ROUTINES] = {0};
  Code c = {.text = buf, .room = sizeof buf, .links = links, .link_room = 256,
            .start = s, .end = en};
  REQUIRE(x64_runtime(&c, plain, OS_MACOS, 0, &entry, routine));
  Error e;
  /* They use the same of the runtime but for the store, so the store decides. */
  Program *user = build("import std::store fn main(){let mut b=own(u8,56) "
                        "store::read(b).count}",
                        &e);
  Program *p = build("import std::args fn main(){let b=own(u8,56) "
                     "args::count()+len(b)}",
                     &e);
  REQUIRE(p && user);
  Text t = {.text = c.text, .size = c.size, .entry = entry,
            .start = s, .end = en, .nf = 1, .main_id = 0,
            .links = c.links, .nlinks = c.nlinks, .system = OS_MACOS,
            .isa = ISA_X86_64, .mode = MODE_APPLICATION, .p = &user->ir};
  uint32_t got[ROUTINES];
  REQUIRE(witness_runtime(&t, got));
  t.p = &p->ir;
  REQUIRE(!witness_runtime(&t, got));
  release(user);
  release(p);
}
static unsigned forged_seen;
static void forge_store_claim(void *context, unsigned function, Claim *made) {
  const Program *p = context;
  const IR *src = &p->ir;
  unsigned sr = UINT32_MAX;
  for (unsigned j = src->f[function].first; j < src->f[function].end; j++)
    if (src->ins[j].op == STORE_READ)
      sr = j;
  if (sr == UINT32_MAX)
    return;
  IR *ir = calloc(1, sizeof *ir);
  unsigned char code[512];
  Link links[16];
  REQUIRE(ir && made->size <= sizeof code && made->nlinks <= 16);
  ir_copy(ir, src);
  memcpy(code, made->code, made->size);
  memcpy(links, made->links, made->nlinks * sizeof *links);
  ir->ins[ir->ins[sr].arg[0]].type = VIEW;
  Claim claim = *made;
  claim.code = code;
  claim.links = links;
  Layout layout;
  layout_all(ir, &layout);
  Witness *w = witness_open(ir, &layout);
  REQUIRE(w);
  REQUIRE(!witness_function(w, function, &claim));
  REQUIRE(!strcmp(witness_reason(w), "an access reaches what it may not"));
  witness_close(w);
  ir->ins[ir->ins[sr].arg[0]].type = LOAN;
  unsigned k = 0;
  while (k < claim.nlinks && links[k].target != LINK_ROUTINE(ROUTINE_STORE_READ))
    k++;
  REQUIRE(k < claim.nlinks);
  links[k].target = LINK_ROUTINE(ROUTINE_STORE_COMMIT);
  w = witness_open(ir, &layout);
  REQUIRE(w);
  REQUIRE(!witness_function(w, function, &claim));
  witness_close(w);
  ir_discard(ir);
  free(ir);
  forged_seen++;
}
static void test_forged_store_witness(void) {
  Error e;
  Program *p = build("import std::store fn main(){let mut b=own(u8,56) "
                     "store::read(b).count}",
                     &e);
  REQUIRE(p);
  forged_seen = 0;
  Observer obs = {.context = p, .claimed = forge_store_claim};
  Object o = {0};
  REQUIRE(emit_observed(p, find_target("x86_64-macos"), &o, &e, &obs) &&
          !obs.repeated && forged_seen == 1);
  free_object(&o);
  release(p);
}
static void test_followed_store_runtimes(void) {
  const char *wrong = stores_followed();
  if (wrong)
    fprintf(stderr, "%s\n", wrong);
  REQUIRE(!wrong);
}
int main(void) {
  test_frontend_and_grants();
  test_validator_rules();
  test_interpreter_outcomes();
  test_targets_and_all_store_runtimes();
  test_non_store_rejects_store_runtime();
  test_forged_store_witness();
  test_followed_store_runtimes();
  return 0;
}
