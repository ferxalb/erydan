/* std::random, std::time and std::config (EryIR 16, ADR 039): what the frontend
   takes, each rule of the validator, the host of the interpreter and its
   answers, every runtime for each system, and what the witness refuses. Then the
   machine code is followed, in ambient_followed.c. */
#include "../ir_tables.h"
#include "ambient_followed.h"
#include "backend/native/native.h"
#include "ir/validator.h"
#include "std/library.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(c)                                                             \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "ambient test failed at line %d: %s\n", __LINE__, #c);   \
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
static const char draws[] =
    "import std::random fn main(){let mut b=own(u8,8) "
    "if random::fill(b){return 1000+cast(u64,b[0])} cast(u64,b[0])}";
static const char tells[] = "import std::time fn main(){time::now()}";
static const char asks[] =
    "import std::config fn main(){let mut b=own(u8,8) "
    "let r=config::get(b\"PORT\",b) "
    "cast(u64,cast(u8,r.status))*1000000+r.count*1000+cast(u64,b[0])}";

static void test_frontend(void) {
  /* Only a module of the library has these names. */
  static const char *const no[] = {
      "fn main(){let mut b=own(u8,8) host_entropy(b)}",
      "fn main(){host_wall_clock()}",
      "fn main(){let mut b=own(u8,8) host_setting(b\"A\",b)}"};
  Error e;
  for (unsigned k = 0; k < 3; k++)
    REQUIRE(!build(no[k], &e) && e.code == 205);
  static const char *const wrong[] = {
      "import std::random fn main(){let b=b\"abc\" "
      "if random::fill(b){return 1} 0}",
      "import std::random fn main(){let mut b=own(u64,4) "
      "if random::fill(b){return 1} 0}",
      "import std::config fn main(){let b=b\"abc\" "
      "config::get(b\"A\",b).count}",
      "import std::config fn main(){let a=own(u64,1) let mut b=own(u8,4) "
      "config::get(a,b).count}",
      "import std::config fn main(){let mut b=own(u8,4) "
      "config::get(b,b).count}"};
  for (unsigned k = 0; k < sizeof wrong / sizeof *wrong; k++)
    REQUIRE(!build(wrong[k], &e));
  static const struct {
    const char *text;
    Effect effect;
    unsigned code;
  } each[] = {{draws, EFFECT_ENTROPY, 30},
              {tells, EFFECT_WALL_CLOCK, 31},
              {asks, EFFECT_SETTING, 32}};
  const Host streams = {0};
  for (unsigned k = 0; k < 3; k++) {
    Program *p = build(each[k].text, &e);
    uint64_t v;
    REQUIRE(p && uses_ambient(p));
    for (unsigned j = 0; j < 3; j++)
      REQUIRE(uses_effect(p, each[j].effect) == (j == k) &&
              reaches_effect(p, each[j].effect) == (j == k));
    REQUIRE(!evaluate(p, &v, &e) && e.code == each[k].code);
    REQUIRE(!evaluate_with(p, &streams, &v, &e) && e.code == each[k].code);
    const Ambient none = {0};
    const Grants g = {.ambient = &none};
    REQUIRE(!evaluate_granted(p, &g, &v, &e) && e.code == each[k].code);
    release(p);
  }
  Program *p = build("fn main(){7}", &e);
  REQUIRE(p && !uses_ambient(p) && ambient_permitted(p, NULL, &e));
  release(p);
}
static unsigned found(const IR *p, unsigned op) {
  for (unsigned j = 0; j < p->count; j++)
    if (p->ins[j].op == op)
      return j;
  REQUIRE(false);
  return 0;
}
static void test_validator(void) {
  Error e;
  static const char *const texts[] = {draws, tells, asks};
  static IR copy;
  for (unsigned t = 0; t < 3; t++) {
    Program *p = build(texts[t], &e);
    REQUIRE(p);
    const unsigned at = found(&p->ir, ENTROPY + t);
    const Inst i = p->ir.ins[at];
#define BREAKS(change)                                                         \
  do {                                                                         \
    ir_copy(&copy, &p->ir);                                                    \
    REQUIRE(validate(&copy));                                                  \
    change;                                                                    \
    REQUIRE(!validate(&copy));                                                 \
  } while (0)
    BREAKS(copy.ins[at].type = BOOL);
    BREAKS(copy.ins[at].type = U32);
    BREAKS(copy.ins[at].elem = U8);
    BREAKS(copy.ins[at].target = 1);
    BREAKS(copy.ins[at].n++);
    if (i.op != WALL_CLOCK) {
      const unsigned into = i.arg[i.op == SETTING];
      BREAKS(copy.ins[at].n--);
      BREAKS(copy.ins[into].type = VIEW);
      BREAKS(copy.ins[into].elem = U64);
      BREAKS(copy.ins[at].arg[i.op == SETTING] = UINT32_MAX);
    }
    if (i.op == SETTING) {
      BREAKS(copy.ins[i.arg[0]].elem = U16);
      BREAKS(copy.ins[at].arg[0] = i.arg[1]);
      BREAKS(copy.ins[at].arg[1] = i.arg[0]);
      /* Each fits the other place but for this: the name is only lent to read. */
      BREAKS((copy.ins[at].arg[0] = i.arg[1], copy.ins[at].arg[1] = i.arg[0]));
    }
    release(p);
  }
  ir_discard(&copy);
}

/* A host that says what a test tells it to. */
typedef struct {
  bool fails;
  uint64_t time;
  Moved says;
  const char *value;
  unsigned asked;
  char name[SETTING_NAME_BYTES + 1];
  size_t room;
} Model;
static bool model_fill(void *context, unsigned char *to, size_t n) {
  Model *m = context;
  m->asked++;
  m->room = n;
  memset(to, 9, n);
  return !m->fails;
}
static uint64_t model_now(void *context) { return ((Model *)context)->time; }
static Moved model_setting(void *context, const char *name, unsigned char *to,
                           size_t n) {
  Model *m = context;
  m->asked++;
  m->room = n;
  snprintf(m->name, sizeof m->name, "%s", name);
  if (m->value)
    memcpy(to, m->value, strlen(m->value));
  return m->says;
}
static uint64_t run(const char *text, Model *m) {
  const Ambient a = {m, model_fill, model_now, model_setting};
  const Grants g = {.ambient = &a};
  Error e;
  uint64_t v = 0;
  Program *p = build(text, &e);
  REQUIRE(p);
  REQUIRE(evaluate_granted(p, &g, &v, &e));
  release(p);
  return v;
}
static void test_interpreter(void) {
  Model m = {0};
  REQUIRE(run(draws, &m) == 1009 && m.asked == 1 && m.room == 8);
  m = (Model){.fails = true};
  REQUIRE(run(draws, &m) == 0 && m.asked == 1); /* and nothing of it is left */
  m = (Model){.time = UINT64_C(1767225600000000005)};
  REQUIRE(run(tells, &m) == UINT64_C(1767225600000000005));
  m = (Model){0};
  REQUIRE(run(tells, &m) == 0);
  static const struct {
    Moved says;
    uint64_t want;
  } cases[] = {{{OUTCOME_OK, 8}, 8065},
               {{OUTCOME_OK, 0}, 65},
               {{OUTCOME_MISSING, 0}, 1000065},
               {{OUTCOME_SMALL, 9}, 2009065},
               {{OUTCOME_LARGE, 0}, 3000065},
               /* What no honest host says. */
               {{OUTCOME_OK, 9}, 7000065},
               {{OUTCOME_SMALL, 8}, 7000065},
               {{OUTCOME_SMALL, ARGUMENT_BYTES + 1}, 7000065},
               {{OUTCOME_MISSING, 1}, 7000065},
               {{OUTCOME_LARGE, 1}, 7000065},
               {{OUTCOME_INVALID, 0}, 7000065},
               {{OUTCOME_EXISTS, 0}, 7000065},
               {{(AccessOutcome)99, 0}, 7000065}};
  for (unsigned k = 0; k < sizeof cases / sizeof *cases; k++) {
    m = (Model){.says = cases[k].says, .value = "A"};
    REQUIRE(run(asks, &m) == cases[k].want);
    REQUIRE(m.asked == 1 && m.room == 8 && !strcmp(m.name, "PORT"));
  }
  /* A name that is none never reaches a host. */
  m = (Model){.value = "A"};
  REQUIRE(run("import std::config fn main(){let mut b=own(u8,8) "
              "let r=config::get(b\"ERYDAN_STORE_DIR\",b) "
              "cast(u64,cast(u8,r.status))}",
              &m) == 4 &&
          !m.asked);
}
static void test_names(void) {
  static const struct {
    const char *name;
    bool good;
  } cases[] = {{"A", true},        {"_", true},         {"PORT_2", true},
               {"", false},        {"2A", false},       {"a", false},
               {"A-B", false},     {"A B", false},      {"A=", false},
               {"ERYDAN", true},   {"ERYDAN_", false},  {"ERYDAN_X", false},
               {"ERYDANX", true},  {"XERYDAN_", true},  {"A\x80", false}};
  for (unsigned k = 0; k < sizeof cases / sizeof *cases; k++)
    REQUIRE(is_setting((const unsigned char *)cases[k].name,
                       strlen(cases[k].name)) == cases[k].good);
  unsigned char longest[65];
  memset(longest, 'Z', sizeof longest);
  REQUIRE(is_setting(longest, 64) && !is_setting(longest, 65));
}

/* Every form of a runtime with every choice of the three parts is made for each
   system, and the witness knows it: nothing leaves the emitter otherwise. */
static void test_targets(void) {
  static const char *const beside[][2] = {
      {"", ""},
      {"import std::io ", "+io::read(b).count"},
      {"import std::fs ", "+fs::read_file(b\"x\",b).count"},
      {"import std::net ", "+net::now()"},
      {"import std::store ", "+store::read(b).count"},
      {"import std::fs import std::net import std::store ",
       "+fs::read_file(b\"x\",b).count+net::now()+store::read(b).count"}};
  static const char *const names[] = {"x86_64-linux", "x86_64-macos",
                                      "aarch64-macos"};
  for (unsigned k = 0; k < sizeof beside / sizeof *beside; k++)
    for (unsigned set = 1; set < 8; set++) {
      char text[700];
      Error e;
      Object o = {0};
      snprintf(text, sizeof text,
               "%s%s%s%sfn main(){let mut b=own(u8,64) 1%s%s%s%s}",
               beside[k][0], set & 1 ? "import std::random " : "",
               set & 2 ? "import std::time " : "",
               set & 4 ? "import std::config " : "", beside[k][1],
               set & 1 ? "+random::number().value" : "",
               set & 2 ? "+time::now()" : "",
               set & 4 ? "+config::get(b\"A\",b).count" : "");
      Program *p = build(text, &e);
      REQUIRE(p);
      for (unsigned t = 0; t < 3; t++)
        for (unsigned app = 0; app < 2; app++) {
          REQUIRE(emit_native_mode(p, find_target(names[t]),
                                   app ? MODE_APPLICATION : MODE_RESULT, &o,
                                   &e));
          free_object(&o);
        }
      /* The others refuse, and write nothing. */
      FILE *sink = tmpfile();
      const Source root = {NULL, (const unsigned char *)text, strlen(text)};
      REQUIRE(sink && !emit_c(p, sink) && !emit_c_part(p, &root, sink) &&
              !ftell(sink));
      fclose(sink);
      REQUIRE(!emit_library(p, find_target(names[0]), &root, &o, &e) &&
              e.code == (uses_store(p) ? 504 : 507));
      release(p);
    }
}
/* A text of one empty function and a runtime with these parts, for a program. */
typedef struct {
  unsigned char bytes[16384];
  Link links[256];
  uint32_t start[1], end[1], routine[ROUTINES];
  Code c;
  Text t;
} Whole;
static void whole(Whole *w, const Program *p, System system, Needs needs) {
  uint32_t entry = 0;
  memset(w, 0, sizeof *w);
  w->c = (Code){.text = w->bytes, .room = sizeof w->bytes, .links = w->links,
                .link_room = 256, .start = w->start, .end = w->end};
  REQUIRE(x64_runtime(&w->c, needs, system, 0, &entry, w->routine));
  w->t = (Text){.text = w->c.text, .size = w->c.size, .entry = entry,
                .start = w->start, .end = w->end, .nf = 1,
                .links = w->links, .nlinks = w->c.nlinks, .system = system,
                .isa = ISA_X86_64, .mode = needs.mode, .p = &p->ir};
}
static void test_parts(void) {
  Error e;
  Program *used[3] = {build(draws, &e), build(tells, &e), build(asks, &e)};
  Program *none = build("fn main(){let b=own(u8,1) len(b)}", &e);
  REQUIRE(used[0] && used[1] && used[2] && none);
  static Whole w;
  uint32_t got[ROUTINES];
  for (unsigned s = 0; s < 2; s++) {
    const System system = s ? OS_MACOS : OS_LINUX;
    for (unsigned k = 0; k < 3; k++) {
      const Needs right = {.memory = k != 1, .streams = k == 2,
                           .arguments = k == 2, .mode = MODE_RESULT,
                           .entropy = k == 0, .wall_clock = k == 1,
                           .setting = k == 2};
      const Program *const p = used[k];
      whole(&w, p, system, right);
      REQUIRE(witness_runtime(&w.t, got));
      REQUIRE(!memcmp(got, w.routine, sizeof got));
      const uint32_t at = w.routine[ROUTINE_ENTROPY + k];
      REQUIRE(at && at < w.t.size);
      /* Any byte of the part that is another. */
      for (uint32_t b = at; b < w.t.size; b++) {
        w.bytes[b] ^= 1;
        REQUIRE(!witness_runtime(&w.t, got));
        w.bytes[b] ^= 1;
      }
      /* Its call that goes elsewhere, or is none, and one that is too many. */
      if (s) {
        Link *last = &w.links[w.t.nlinks - 1];
        const Link kept = *last;
        REQUIRE(kept.at > at);
        last->target = LINK_EXTERNAL(EXTERNAL_RENAMEAT);
        REQUIRE(!witness_runtime(&w.t, got));
        *last = kept;
        last->at--;
        REQUIRE(!witness_runtime(&w.t, got));
        *last = kept;
        w.t.nlinks--;
        REQUIRE(!witness_runtime(&w.t, got));
        w.t.nlinks++;
      }
      REQUIRE(witness_runtime(&w.t, got));
      /* A part that the program does not use, one that it lacks, two. */
      w.t.p = &none->ir;
      REQUIRE(!witness_runtime(&w.t, got));
      w.t.p = &used[(k + 1) % 3]->ir;
      REQUIRE(!witness_runtime(&w.t, got));
      Needs less = right;
      less.entropy = less.wall_clock = less.setting = false;
      whole(&w, p, system, less);
      REQUIRE(!witness_runtime(&w.t, got));
      Needs more = right;
      more.entropy = more.wall_clock = true;
      if (k == 2)
        more.entropy = false;
      whole(&w, p, system, more);
      REQUIRE(!witness_runtime(&w.t, got));
    }
  }
  for (unsigned k = 0; k < 3; k++)
    release(used[k]);
  release(none);
}

/* Claims about the operation itself that are not so. */
typedef struct {
  const Program *p;
  unsigned op, seen;
} Forged;
static const char *why; /* of the last refusal */
static bool takes(const IR *ir, unsigned function, const Claim *c) {
  Layout layout;
  layout_all(ir, &layout);
  Witness *w = witness_open(ir, &layout);
  REQUIRE(w);
  const bool yes = witness_function(w, function, c);
  why = yes ? NULL : witness_reason(w);
  witness_close(w);
  return yes;
}
static void forge(void *context, unsigned function, Claim *made) {
  Forged *f = context;
  const IR *src = &f->p->ir;
  unsigned at = UINT32_MAX;
  for (unsigned j = src->f[function].first; j < src->f[function].end; j++)
    if (src->ins[j].op == f->op)
      at = j;
  if (at == UINT32_MAX)
    return;
  static IR ir;
  Link links[32];
  REQUIRE(made->nlinks <= 32);
  memcpy(links, made->links, made->nlinks * sizeof *links);
  Claim claim = *made;
  claim.links = links;
  ir_copy(&ir, src);
  REQUIRE(takes(&ir, function, &claim));
  const unsigned own = ROUTINE_ENTROPY + f->op - ENTROPY;
  unsigned k = 0;
  while (k < claim.nlinks && links[k].target != LINK_ROUTINE(own))
    k++;
  REQUIRE(k < claim.nlinks);
  /* Each of the other routines in its place. */
  for (unsigned r = ROUTINE_ENTROPY; r <= ROUTINE_SETTING; r++) {
    links[k].target = LINK_ROUTINE(r);
    REQUIRE(takes(&ir, function, &claim) == (r == own));
  }
  links[k].target = LINK_ROUTINE(own);
  if (f->op != WALL_CLOCK) { /* a loan that is only a view */
    const unsigned into = ir.ins[at].arg[f->op == SETTING];
    ir.ins[into].type = VIEW;
    REQUIRE(!takes(&ir, function, &claim));
    ir.ins[into].type = LOAN;
  }
  if (f->op == SETTING) { /* the value for the name */
    const unsigned name = ir.ins[at].arg[0];
    ir.ins[at].arg[0] = ir.ins[at].arg[1];
    REQUIRE(!takes(&ir, function, &claim));
    /* By the rule itself: the other operands are not what the code asks for. */
    REQUIRE(!strcmp(why, "a setting is read over its name"));
    ir.ins[at].arg[0] = name;
  }
  REQUIRE(takes(&ir, function, &claim));
  ir_discard(&ir);
  memset(&ir, 0, sizeof ir);
  f->seen++;
}
static void test_claims(void) {
  static const char *const texts[] = {draws, tells, asks};
  for (unsigned k = 0; k < 3; k++) {
    Error e;
    Object o = {0};
    Program *p = build(texts[k], &e);
    REQUIRE(p);
    Forged f = {p, ENTROPY + k, 0};
    Observer seen = {.context = &f, .claimed = forge};
    REQUIRE(emit_observed(p, find_target("x86_64-linux"), &o, &e, &seen) &&
            !seen.repeated && f.seen == 1);
    free_object(&o);
    release(p);
  }
}
int main(void) {
  test_frontend();
  test_validator();
  test_interpreter();
  test_names();
  test_targets();
  test_parts();
  test_claims();
  const char *wrong = ambient_followed();
  if (wrong)
    fprintf(stderr, "%s\n", wrong);
  REQUIRE(!wrong);
  return 0;
}
