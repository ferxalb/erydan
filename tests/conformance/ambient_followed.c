/* The routines of std::random, std::time and std::config (ADR 039), followed on
   every host: those for x86-64 by the processor of emulate.c, for Linux from the
   start of the process on, and those for macOS on ARM64 in whole programs by that
   of arm64_machine.c. The answers that are expected are written here and are
   taken from no other engine. */
#include "ambient_followed.h"
#include "arm64_machine.h"
#include "backend/native/native.h"
#include "emulate.h"
#include "once.h"
#include "std/library.h"
#include <stdio.h>
#include <string.h>
enum {
  TOP = 65536,
  MOST = 65536,
  ROOM = MOST + 64,
  CODE = 16384,
  STACK_AT = 0x7f000000,
  STATE_AT = 0x10000000,
  WORDS_AT = 0x20000000,
  TEXT_AT = 0x21000000,
  NAME_AT = 0x22000000,
  DATA_AT = 0x30000000,
  OUTSIDE = 0x40000000, /* a function of libSystem, 16 for each */
  BACK = 0x50000000
};
/* What a system says. */
typedef struct {
  unsigned fails;       /* the request that fails, from 1, or none */
  unsigned interrupted; /* how many before the first are, on Linux */
  unsigned piece;       /* the most that it gives at once, or 0 for all */
  bool nothing;         /* it gives none and no error */
  uint64_t seconds, rest;
  bool no_time;
  const char *const *variable;
  unsigned calls; /* what came of it */
  size_t given;
  const char *wrong;
} World;
static char said[256];
static const char *say(const char *system, const char *what, const char *why) {
  snprintf(said, sizeof said, "%s: %s: %s", system, what, why);
  return said;
}
/* The random bytes there are, none of which is 0. */
static unsigned char drawn(size_t k) { return (unsigned char)(1 + k % 251); }
/* How many of n bytes come now, or -1. */
static long draws(World *w, uint64_t n) {
  if (!n || n > 256)
    w->wrong = "more is asked for at once than a system gives";
  if (w->interrupted) {
    w->interrupted--;
    return -4;
  }
  if (++w->calls == w->fails)
    return -5;
  if (w->nothing)
    return 0;
  return (long)(w->piece && w->piece < n ? w->piece : n);
}
static void word_at(unsigned char *to, uint64_t v) {
  for (unsigned k = 0; k < 8; k++)
    to[k] = (unsigned char)(v >> 8 * k);
}

typedef struct {
  Emulated m;
  World *world;
  unsigned char code[CODE], stack[TOP], state[512], words[256], text[ROOM + 64],
      name[80], data[ROOM];
  size_t text_n, name_n, data_n;
  uint32_t routine[ROUTINES];
  const char *wrong;
} Followed;
static unsigned char *reached(void *context, uint64_t at, bool write) {
  Followed *l = context;
  if (at - STACK_AT < TOP)
    return at < l->m.reg[SP] ? NULL : &l->stack[at - STACK_AT];
  if (at - DATA_AT < l->data_n)
    return write ? &l->data[at - DATA_AT] : NULL;
  if (write)
    return NULL;
  return at - STATE_AT < sizeof l->state   ? &l->state[at - STATE_AT]
         : at - WORDS_AT < sizeof l->words ? &l->words[at - WORDS_AT]
         : at - TEXT_AT < l->text_n        ? &l->text[at - TEXT_AT]
         : at - NAME_AT < l->name_n        ? &l->name[at - NAME_AT]
                                           : NULL;
}
static void answer(Followed *l, uint64_t to, const unsigned char *from,
                   size_t n) {
  for (size_t k = 0; k < n; k++) {
    unsigned char *p = reached(l, to + k, true);
    if (!p) {
      l->wrong = "an answer has no room";
      return;
    }
    *p = from[k];
  }
}
static long gives(Followed *l, uint64_t to, uint64_t n) {
  unsigned char some[256];
  const long got = draws(l->world, n);
  for (long k = 0; k < got; k++)
    some[k] = drawn(l->world->given++);
  if (got > 0)
    answer(l, to, some, (size_t)got);
  return got;
}
static long tells(Followed *l, uint64_t clock, uint64_t to) {
  unsigned char both[16];
  if (clock)
    l->wrong = "another clock is asked";
  if (l->world->no_time)
    return -22;
  word_at(both, l->world->seconds);
  word_at(both + 8, l->world->rest);
  answer(l, to, both, sizeof both);
  return 0;
}
/* What a call may take. */
static void spoil(Followed *l, bool function) {
  static const unsigned char lost[] = {CX, 11, DX, SI, DI, 8, 9, 10};
  for (unsigned k = 0; k < (function ? sizeof lost : 2); k++)
    l->m.reg[lost[k]] = UINT64_C(0xbadc0de0badc0de);
  l->m.valid = 0;
}
static void linux_call(Followed *l) {
  uint64_t *r = l->m.reg;
  long got = 0;
  if (r[AX] == 318) {
    if (r[DX])
      l->wrong = "random bytes are asked for in another way";
    got = gives(l, r[DI], r[SI]);
  } else if (r[AX] == 228)
    got = tells(l, r[DI], r[SI]);
  else if (r[AX] != 13)
    l->wrong = "another system call";
  r[AX] = (uint64_t)(int64_t)got;
  spoil(l, false);
}
static void darwin_call(Followed *l, uint64_t which) {
  uint64_t *r = l->m.reg;
  uint64_t got = 0;
  if (r[SP] % 16 != 8)
    l->wrong = "a function is called with another stack";
  if (which == EXTERNAL_GETENTROPY)
    got = gives(l, r[DI], r[SI]) < 0 ? UINT32_MAX : 0;
  else if (which == EXTERNAL_CLOCK)
    got = tells(l, r[DI], r[SI]) ? UINT32_MAX : 0;
  else if (which == EXTERNAL_ENVIRON)
    got = WORDS_AT + 248;
  else
    l->wrong = "another function of the system";
  spoil(l, true);
  r[AX] = got;
  l->m.rip = 0;
  for (unsigned k = 0; k < 8; k++)
    l->m.rip |= (uint64_t)l->stack[r[SP] - STACK_AT + k] << 8 * k;
  r[SP] += 8;
}
static bool follow(Followed *l, uint64_t to) {
  for (unsigned left = 2000000; left && !l->wrong; left--) {
    switch (emulate(&l->m)) {
    case RAN:
      break;
    case STOP_SYSTEM:
      linux_call(l);
      break;
    case STOP_CODE:
      if (l->m.rip == to)
        return true;
      if (l->m.rip - OUTSIDE < 16 * EXTERNALS && !(l->m.rip % 16))
        darwin_call(l, (l->m.rip - OUTSIDE) / 16);
      else
        l->wrong = "a jump out of the code";
      break;
    case BAD_MEMORY:
      l->wrong = "memory that is not its own";
      break;
    case BAD_FLAGS:
      l->wrong = "a condition that nothing set";
      break;
    default:
      l->wrong = "an instruction of another kind";
    }
  }
  if (!l->wrong)
    l->wrong = "no end";
  return false;
}
static void leads(unsigned char *code, uint32_t at, uint64_t to) {
  const uint64_t away = to - at - 4;
  for (unsigned k = 0; k < 4; k++)
    code[at + k] = (unsigned char)(away >> 8 * k);
}
/* The environment behind one argument, as a process finds it. */
static void surroundings(Followed *l, const char *const *variable) {
  unsigned char *words = l->words;
  size_t n = 1, k = 0;
  word_at(words, 1);
  word_at(words + 8, TEXT_AT);
  for (; variable && variable[k]; k++) {
    word_at(words + 24 + 8 * k, TEXT_AT + n);
    strcpy((char *)l->text + n, variable[k]);
    n += strlen(variable[k]) + 1;
  }
  l->text_n = n;
  word_at(words + 248, WORDS_AT + 24);
}
/* Linux: a whole runtime of a program that uses all three, from its entry to its
   call of main. macOS: the parts alone, with the calls of the system linked. */
static bool begins(Followed *l, World *w, System system) {
  static unsigned char text[CODE];
  static unsigned turn;
  const unsigned form = turn++;
  Link links[128];
  uint32_t at[1] = {0}, past[1] = {0}, entry = 0;
  const Needs needs = {.memory = true, .streams = true, .arguments = true,
                       .files = form & 1, .network = form >> 1 & 1,
                       .entropy = true, .wall_clock = true, .setting = true,
                       .mode = form >> 2 & 1 ? MODE_APPLICATION : MODE_RESULT};
  Code c = {.text = text, .room = sizeof text, .links = links,
            .link_room = 128, .start = at, .end = past};
  memset(l, 0, sizeof *l);
  l->world = w;
  surroundings(l, w->variable);
  if (!(system == OS_LINUX
            ? x64_runtime(&c, needs, system, 0, &entry, l->routine)
            : x64_ambient(&c, needs, system, l->routine))) {
    l->wrong = "there is no such runtime";
    return false;
  }
  memcpy(l->code, c.text, c.size);
  for (uint32_t k = 0; k < c.nlinks; k++)
    leads(l->code, links[k].at,
          links[k].target ? OUTSIDE + 16 * (uint64_t)(LINK_EXTERNAL(0) -
                                                      links[k].target)
                          : BACK);
  memset(l->stack, 0xa5, sizeof l->stack);
  l->m = (Emulated){.code = l->code, .size = c.size, .reach = reached,
                    .context = l};
  l->m.reg[SP] = STACK_AT + TOP - sizeof l->words;
  if (system != OS_LINUX) {
    l->m.reg[15] = STATE_AT;
    return true;
  }
  /* The start of a process is at the top of its stack. */
  memcpy(l->stack + TOP - sizeof l->words, l->words, sizeof l->words);
  return follow(l, BACK);
}
static uint64_t calls(Followed *l, unsigned which, const uint64_t given[4]) {
  static const unsigned char into[] = {DI, SI, DX, CX},
                             saved[] = {BX, BP, SP, 12, 13, 14, 15};
  uint64_t kept[GENERAL_REGISTERS];
  if (!l->routine[which] && which != ROUTINE_ENTROPY)
    l->wrong = "there is no such routine";
  for (unsigned k = 0; k < GENERAL_REGISTERS; k++)
    if (k != SP && k != 15)
      l->m.reg[k] = UINT64_C(0x1234567800000000) + k;
  memcpy(kept, l->m.reg, sizeof kept);
  for (unsigned k = 0; k < 4; k++)
    l->m.reg[into[k]] = given[k];
  l->m.valid = 0;
  l->m.reg[SP] -= 8;
  word_at(&l->stack[l->m.reg[SP] - STACK_AT], BACK);
  l->m.rip = l->routine[which];
  if (!follow(l, BACK))
    return 0;
  for (unsigned k = 0; k < sizeof saved; k++)
    if (l->m.reg[saved[k]] != kept[saved[k]])
      l->wrong = "a register of the caller is changed";
  return l->m.reg[AX];
}

/* One engine for what follows: the result, and the bytes that were written. */
typedef struct {
  unsigned op;
  const char *name;
  size_t name_n, room;
} Ask;
typedef const char *On(System, World *, const Ask *, uint64_t *,
                       unsigned char *);
static const char *on_x64(System system, World *w, const Ask *a,
                          uint64_t *result, unsigned char *out) {
  static Followed l;
  if (!begins(&l, w, system))
    return l.wrong;
  l.name_n = a->name_n;
  if (a->name_n)
    memcpy(l.name, a->name, a->name_n);
  l.data_n = a->room;
  memset(l.data, 0xee, sizeof l.data);
  const uint64_t into[] = {DATA_AT, a->room, 0, 0},
                 named[] = {NAME_AT, a->name_n, DATA_AT, a->room};
  *result = calls(&l,
                  a->op == ENTROPY      ? ROUTINE_ENTROPY
                  : a->op == WALL_CLOCK ? ROUTINE_WALL_CLOCK
                                        : ROUTINE_SETTING,
                  a->op == SETTING ? named : into);
  memcpy(out, l.data, a->room);
  return l.wrong;
}

/* macOS on ARM64, where the program prints its result and then its bytes. */
static bool on_system(void *context, ArmCall *c) {
  World *w = context;
  const uint64_t *x = c->x;
  if (!strcmp(c->name, "_getentropy")) {
    const long got = draws(w, x[1]);
    unsigned char *to = arm64_memory(c, x[0], x[1], true);
    if (!to)
      c->wrong = "random bytes have no room";
    for (long k = 0; to && k < got; k++)
      to[k] = drawn(w->given++);
    c->answer = got < 0 ? UINT64_MAX : 0;
    c->error = got < 0 ? 5 : 0;
    return true;
  }
  if (!strcmp(c->name, "_clock_gettime") && !x[0]) {
    unsigned char *to = arm64_memory(c, x[1], 16, true);
    if (!to)
      c->wrong = "the time has no room";
    else if (!w->no_time) {
      word_at(to, w->seconds);
      word_at(to + 8, w->rest);
    }
    c->answer = w->no_time ? UINT64_MAX : 0;
    return true;
  }
  if (strcmp(c->name, "__NSGetEnviron") != 0)
    return false;
  unsigned char *lent = arm64_memory(c, ARM64_LENT_AT, ARM64_LENT, true);
  size_t n = 512;
  unsigned k = 0;
  if (!lent) {
    c->wrong = "the variables have no place";
    return true;
  }
  word_at(lent, ARM64_LENT_AT + 8);
  for (; w->variable && w->variable[k]; k++) {
    const size_t bytes = strlen(w->variable[k]) + 1;
    if (n + bytes > ARM64_LENT) {
      c->wrong = "this test has no room for the variables";
      return true;
    }
    word_at(lent + 8 + 8 * k, ARM64_LENT_AT + n);
    memcpy(lent + n, w->variable[k], bytes);
    n += bytes;
  }
  word_at(lent + 8 + 8 * k, 0);
  c->answer = ARM64_LENT_AT;
  return true;
}
static Program *program(const char *root, Error *e) {
  static Source sources[1 + STANDARD_MODULES];
  sources[0] = (Source){NULL, (const unsigned char *)root, strlen(root)};
  for (unsigned k = 0; k < STANDARD_MODULES; k++)
    sources[1 + k] = *standard_source(k);
  return compile_modules(sources, 1, e);
}
static const char *on_arm(System system, World *w, const Ask *a,
                          uint64_t *result, unsigned char *out) {
  static ArmRun run;
  char text[700], name[200] = "";
  Error e;
  Object o = {0};
  for (size_t k = 0; k < a->name_n; k++)
    snprintf(name + 2 * k, sizeof name - 2 * k, "%02x",
             (unsigned char)a->name[k]);
  (void)system;
  if (a->op == WALL_CLOCK)
    snprintf(text, sizeof text, "import std::time fn main(){time::now()}");
  else {
    char spelled[400] = "";
    for (size_t k = 0; k < a->name_n; k++)
      snprintf(spelled + 4 * k, sizeof spelled - 4 * k, "\\x%.2s",
               name + 2 * k);
    if (a->op == SETTING)
      snprintf(text, sizeof text,
               "import std::config import std::io fn main(){"
               "let mut b=own(u8,%zu) let mut i=0 "
               "while i<len(b){b[i]=238u8 i=i+1} let r=config::get(b\"%s\",b) "
               "if io::write_all(b).status!=io::Status::Ok{return 1} "
               "cast(u64,cast(u8,r.status))*4294967296+r.count}",
               a->room, spelled);
    else
      snprintf(text, sizeof text,
               "import std::random import std::io fn main(){"
               "let mut b=own(u8,%zu) let ok=random::fill(b) "
               "if io::write_all(b).status!=io::Status::Ok{return 1} "
               "if ok{return len(b)} 7*4294967296}",
               a->room);
  }
  Program *p = program(text, &e);
  if (!p)
    return e.message;
  const bool made = emit_once(p, find_target("aarch64-macos"), &o, &e);
  release(p);
  if (!made)
    return e.message;
  run = (ArmRun){.outside = on_system, .context = w, .lends = true};
  const bool ended = arm64_run(&o, &run);
  free_object(&o);
  if (!ended)
    return run.wrong;
  unsigned long long v;
  if (run.status || run.written[0] <= a->room ||
      sscanf(run.output[0] + a->room, "%llu", &v) != 1)
    return "it ends in another way";
  *result = v;
  memcpy(out, run.output[0], a->room);
  return NULL;
}

static const char *random_bytes(On *on, System system, const char *called,
                                bool whole) {
  static const size_t sizes[] = {0, 1, 255, 256, 257, 512, 600, 65536};
  static unsigned char out[ROOM];
  for (unsigned k = 0; k < sizeof sizes / sizeof *sizes; k++) {
    const size_t n = sizes[k];
    if (!whole && n > 4000) /* what the other processor can print */
      continue;
    const unsigned asked = (unsigned)((n + 255) / 256);
    /* At once; in pieces and after a signal; and each request in turn fails. */
    for (unsigned way = 0; way < 3 + (asked < 4 ? asked : 4); way++) {
      const bool linux = system == OS_LINUX;
      if (!linux && (way == 1 || way == 2))
        continue;
      World w = {.piece = way == 1 ? 100 : 0, .interrupted = way == 1 ? 3 : 0,
                 .nothing = way == 2, .fails = way > 2 ? way - 2 : 0};
      const bool fails = n && way > 1;
      uint64_t result = 1;
      const char *why =
          on(system, &w, &(Ask){.op = ENTROPY, .room = n}, &result, out);
      if (!why)
        why = w.wrong;
      if (!why && result != (fails ? UINT64_C(7) << 32 : n))
        why = "another result";
      if (!why && !way && w.calls != asked)
        why = "another number of requests";
      for (size_t j = 0; !why && j < n; j++)
        if (out[j] != (fails ? 0 : drawn(j)))
          why = fails ? "a part of the bytes is left" : "other bytes";
      if (why)
        return say(called, "random bytes", why);
    }
  }
  return NULL;
}
static const char *times(On *on, System system, const char *called) {
  static const struct {
    uint64_t seconds, rest;
    bool none;
    uint64_t want;
  } cases[] = {
      {0, 0, false, 0},
      {0, 1, false, 1},
      {1767225600, 5, false, UINT64_C(1767225600000000005)},
      {UINT64_C(18446744072), 999999999, false, UINT64_C(18446744072999999999)},
      {UINT64_C(18446744073), 0, false, 0},
      {UINT64_MAX, 999999999, false, 0}, /* before 1970 */
      {UINT64_C(1) << 63, 0, false, 0},
      {1767225600, 5, true, 0}};
  for (unsigned k = 0; k < sizeof cases / sizeof *cases; k++) {
    World w = {.seconds = cases[k].seconds, .rest = cases[k].rest,
               .no_time = cases[k].none};
    uint64_t result = 1;
    unsigned char none[1];
    const char *why = on(system, &w, &(Ask){.op = WALL_CLOCK}, &result, none);
    if (!why && result != cases[k].want)
      why = "another time";
    if (why)
      return say(called, "the time of day", why);
  }
  return NULL;
}
static const char *setting(On *on, System system, const char *called,
                           const char *const *variable, const char *name,
                           size_t name_n, size_t room, unsigned status,
                           uint64_t count, const char *value) {
  static unsigned char out[ROOM];
  World w = {.variable = variable};
  uint64_t result = 1;
  const Ask ask = {SETTING, name, name_n, room};
  const char *why = on(system, &w, &ask, &result, out);
  if (!why && result != ((uint64_t)status << 32 | count))
    why = "another result";
  const size_t written = status ? 0 : (size_t)count;
  if (!why && written && memcmp(out, value, written))
    why = "another value";
  for (size_t k = written; !why && k < room; k++)
    if (out[k] != 0xee)
      why = "a byte is written that is no part of the value";
  return why ? say(called, *name ? name : "a setting", why) : NULL;
}
static const char *settings(On *on, System system, const char *called,
                            bool whole) {
  enum { FINE, MISSING, SMALL, LARGE, INVALID };
  static char longest[72], past[72], holds_longest[80];
  static char most[MOST + 8] = "B=", more[MOST + 8] = "C=";
  memset(longest, 'L', 64);
  memset(past, 'L', 65);
  snprintf(holds_longest, sizeof holds_longest, "%s=yes", longest);
  memset(most + 2, 'v', MOST);
  memset(more + 2, 'v', MOST + 1);
  const char *const usual[] = {"PORT=8080", "PORTS=1",   "POR=2",
                               "TOKEN=a=b", "EMPTY=",    "PORT=9090",
                               "NAKED",     "ERYDANX=3", "ERYDAN_X=4",
                               "_=5",       holds_longest, "lower=6",
                               "",          "=7",        NULL};
  const char *const none[] = {NULL};
  static const struct {
    const char *name;
    size_t n, room;
    unsigned status;
    uint64_t count;
    const char *value;
  } cases[] = {{"PORT", 4, 16, FINE, 4, "8080"},
               {"PORT", 4, 4, FINE, 4, "8080"},
               {"PORT", 4, 3, SMALL, 4, NULL},
               {"PORT", 4, 0, SMALL, 4, NULL},
               {"PORTS", 5, 9, FINE, 1, "1"},
               {"POR", 3, 9, FINE, 1, "2"},
               {"PO", 2, 9, MISSING, 0, NULL},
               {"TOKEN", 5, 9, FINE, 3, "a=b"},
               {"EMPTY", 5, 9, FINE, 0, ""},
               {"EMPTY", 5, 0, FINE, 0, ""},
               {"NAKED", 5, 9, MISSING, 0, NULL},
               {"ERYDANX", 7, 9, FINE, 1, "3"},
               {"ERYDAN", 6, 9, MISSING, 0, NULL},
               {"ERYDAN_", 7, 9, INVALID, 0, NULL},
               {"ERYDAN_X", 8, 9, INVALID, 0, NULL},
               {"XERYDAN_", 8, 9, MISSING, 0, NULL},
               {"_", 1, 9, FINE, 1, "5"},
               {"", 0, 9, INVALID, 0, NULL},
               {"9A", 2, 9, INVALID, 0, NULL},
               {"A9", 2, 9, MISSING, 0, NULL},
               {"lower", 5, 9, INVALID, 0, NULL},
               {"A=B", 3, 9, INVALID, 0, NULL},
               {"A\0B", 3, 9, INVALID, 0, NULL},
               {"A\xc1", 2, 9, INVALID, 0, NULL}};
  const char *why = NULL;
  for (unsigned k = 0; k < sizeof cases / sizeof *cases && !why; k++)
    why = setting(on, system, called, usual, cases[k].name, cases[k].n,
                  cases[k].room, cases[k].status, cases[k].count,
                  cases[k].value);
  if (!why)
    why = setting(on, system, called, usual, longest, 64, 9, FINE, 3, "yes");
  if (!why)
    why = setting(on, system, called, usual, past, 65, 9, INVALID, 0, NULL);
  if (!why)
    why = setting(on, system, called, none, "PORT", 4, 9, MISSING, 0, NULL);
  /* Each byte as the second of a name. */
  for (unsigned c = 0; c < 256 && whole && !why; c++) {
    const char name[2] = {'A', (char)c};
    const bool good =
        c == '_' || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
    why = setting(on, system, called, none, name, 2, 9,
                  good ? MISSING : INVALID, 0, NULL);
  }
  const char *const big[] = {most, NULL}, *const bigger[] = {more, NULL};
  if (!why && whole)
    why = setting(on, system, called, big, "B", 1, MOST, FINE, MOST, most + 2);
  if (!why && whole)
    why = setting(on, system, called, big, "B", 1, MOST - 1, SMALL, MOST, NULL);
  if (!why && whole)
    why = setting(on, system, called, bigger, "C", 1, ROOM, LARGE, 0, NULL);
  return why;
}
const char *ambient_followed(void) {
  static const struct {
    On *on;
    System system;
    const char *called;
    bool whole; /* with the largest requests too */
  } each[] = {{on_x64, OS_LINUX, "x86_64-linux", true},
              {on_x64, OS_MACOS, "x86_64-macos", true},
              {on_arm, OS_MACOS, "aarch64-macos", false}};
  const char *why = NULL;
  for (unsigned k = 0; k < 3 && !why; k++) {
    why = random_bytes(each[k].on, each[k].system, each[k].called,
                       each[k].whole);
    if (!why)
      why = times(each[k].on, each[k].system, each[k].called);
    if (!why)
      why = settings(each[k].on, each[k].system, each[k].called,
                     each[k].whole);
  }
  return why;
}
