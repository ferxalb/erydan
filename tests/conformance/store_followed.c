/* The store runtimes of two systems that few hosts are, followed on every host:
   the machine code for Linux on x86-64 from the start of the process on, routine
   by routine, by the processor of emulate.c, and whole programs for macOS on
   ARM64 by that of arm64_machine.c. Both meet the directory of store_disk.c. It
   shows what the code asks of a system and what it makes of the answers, and
   nothing about that system itself, where std_store runs the same programs. */
#include "arm64_machine.h"
#include "backend/native/native.h"
#include "emulate.h"
#include "once.h"
#include "std/library.h"
#include "store_disk.h"
#include <stdio.h>
#include <string.h>
/* The outcomes, written here again. */
enum { FINE, MISSING, SMALL, BUSY, CONFLICT, INVALID, FAILED, UNKNOWN_COMMIT };
enum { SNAP = 56, SPACE = 64 };
static char said[256];
static const char *say(const char *system, const char *what, const Disk *d,
                       const char *why) {
  snprintf(said, sizeof said, "%s: %s, call %u fails by %d: %s, after %s",
           system, what, d->fails, (int)d->how, why, d->calls);
  return said;
}

/* One request and what has to come of it. The calls have F for a flush. */
typedef struct {
  const char *what;
  bool commits;
  unsigned expected; /* the generation, or the room of a read */
  unsigned status;
  const char *calls;
} Ask;
static void snapshot(unsigned char to[SNAP], unsigned generation) {
  static const unsigned char head[] = {'E', 'S', 'N', 'A', 'P', '1', 2, 0, 1};
  memset(to, 0, SNAP);
  memcpy(to, head, sizeof head);
  to[16] = 8;
  to[24] = (unsigned char)generation;
  to[48] = (unsigned char)(0x40 + generation);
}
static void live(Disk *d, unsigned generation) {
  d->file[LIVE_FILE] = (DiskFile){.there = true, .regular = true, .n = SNAP};
  snapshot(d->file[LIVE_FILE].bytes, generation);
}

/* Linux on x86-64. The numbers are those of its interface. */
enum {
  TOP = 1 << 16,
  STACK_AT = 0x7f000000,
  TEXT_AT = 0x20000000,
  DATA_AT = 0x30000000,
  BACK = 0x40000000,
  CODE = 8192
};
typedef struct {
  Emulated m;
  Disk *disk;
  unsigned char code[CODE], stack[TOP], text[256], data[FILE_ROOM];
  size_t data_n;
  bool writable; /* the data */
  uint32_t routine[ROUTINES], main;
  const char *opens; /* the directory, or NULL */
  unsigned interrupted, opened, ignored;
  DiskError refuses;
  const char *wrong;
} Linux;
static unsigned char *reached(void *context, uint64_t at, bool write) {
  Linux *l = context;
  if (at - STACK_AT < TOP)
    return at < l->m.reg[SP] ? NULL : &l->stack[at - STACK_AT];
  if (at - TEXT_AT < sizeof l->text)
    return write ? NULL : &l->text[at - TEXT_AT];
  if (at - DATA_AT < l->data_n)
    return write && !l->writable ? NULL : &l->data[at - DATA_AT];
  return NULL;
}
/* Bytes that a call names, each of which the program must have. */
static bool bytes(Linux *l, uint64_t at, size_t n, unsigned char *out,
                  const unsigned char *in) {
  for (size_t k = 0; k < n; k++) {
    unsigned char *p = reached(l, at + k, in != NULL);
    if (!p) {
      l->wrong = "a call for memory that is not its own";
      return false;
    }
    if (in)
      *p = in[k];
    else
      out[k] = *p;
  }
  return true;
}
static bool text_at(Linux *l, uint64_t at, char to[64]) {
  for (unsigned k = 0; k < 64; k++) {
    if (!bytes(l, at + k, 1, (unsigned char *)to + k, NULL))
      return false;
    if (!to[k])
      return true;
  }
  l->wrong = "a name without an end";
  return false;
}
static uint64_t linux_number(long r) {
  static const unsigned char number[DISK_ERRORS] = {
      [NO_FILE] = 2,     [INTERRUPTED_CALL] = 4, [DISK_ERROR] = 5,
      [WOULD_WAIT] = 11, [A_LINK] = 40,          [NO_DEVICE] = 6,
      [NO_SUCH_CALL] = 95, [NO_TERMINAL] = 25,   [NO_ARGUMENT] = 22,
      [DENIED] = 13};
  return r < 0 ? (uint64_t) - (int64_t)number[-r] : (uint64_t)r;
}
static long linux_open(Linux *l, const uint64_t *r) {
  enum { ALWAYS = 0x100 | 0x800 | 0x20000 | 0x80000 };
  char name[64];
  const uint32_t flags = (uint32_t)r[DX];
  if (!text_at(l, r[SI], name))
    return -DISK_ERROR;
  if ((int32_t)r[DI] == -100) {
    if (!l->opens || strcmp(name, l->opens) || flags != 0xb0000)
      l->wrong = "another directory is opened";
    if (l->opened++ < l->interrupted)
      return -INTERRUPTED_CALL;
    return l->refuses ? -(long)l->refuses : DIRECTORY_FD;
  }
  if ((flags & ~0xc1u) != ALWAYS)
    l->wrong = "a file is opened with other flags";
  return disk_open(l->disk, (int)r[DI], name,
                   (DiskOpen){flags & 1, flags & 0x40, flags & 0x80,
                              (unsigned)r[10]});
}
static long linux_call(Linux *l) {
  const uint64_t *r = l->m.reg;
  Disk *d = l->disk;
  unsigned char part[FILE_ROOM];
  char name[64], as[64];
  long got;
  switch (r[AX]) {
  case 0:
    got = r[DX] > sizeof part ? -DISK_ERROR
                              : disk_read(d, (long)r[DI], part, r[DX]);
    return got > 0 && !bytes(l, r[SI], (size_t)got, NULL, part) ? -DISK_ERROR
                                                                : got;
  case 1:
    return r[DX] > sizeof part || !bytes(l, r[SI], r[DX], part, NULL)
               ? -DISK_ERROR
               : disk_write(d, (long)r[DI], part, r[DX]);
  case 3:
    return disk_close(d, (long)r[DI]);
  case 5: {
    unsigned char status[144];
    bool regular;
    uint64_t size;
    memset(status, 0xa5, sizeof status);
    if ((got = disk_look(d, (long)r[DI], &regular, &size)))
      return got;
    memcpy(status + 24, regular ? "\x80\x81\0\0" : "\x80\x21\0\0", 4);
    for (unsigned k = 0; k < 8; k++)
      status[48 + k] = (unsigned char)(size >> 8 * k);
    return bytes(l, r[SI], sizeof status, NULL, status) ? 0 : -DISK_ERROR;
  }
  case 13:
    l->ignored |= r[DI] == 13 ? 1 : r[DI] == 25 ? 2 : 4;
    return 0;
  case 73:
    if (r[SI] != 6)
      l->wrong = "a lock that waits";
    return disk_lock(d, (long)r[DI]);
  case 74:
    return disk_settle(d, (long)r[DI], true);
  case 257:
    return linux_open(l, r);
  case 263:
    if (r[DX])
      l->wrong = "a directory is removed";
    return text_at(l, r[SI], name) ? disk_remove(d, (int)r[DI], name)
                                   : -DISK_ERROR;
  case 264:
    return text_at(l, r[SI], name) && text_at(l, r[10], as)
               ? disk_rename(d, (int)r[DI], name, (int)r[DX], as)
               : -DISK_ERROR;
  default:
    l->wrong = "another system call";
    return -DISK_ERROR;
  }
}
/* Goes on until the code is left, which has to be at `to`. */
static bool follow(Linux *l, uint64_t to) {
  for (unsigned left = 200000; left && !l->wrong; left--) {
    switch (emulate(&l->m)) {
    case RAN:
      break;
    case STOP_SYSTEM:
      l->m.reg[AX] = linux_number(linux_call(l));
      l->m.reg[CX] = l->m.reg[11] = UINT64_C(0xbadc0de0badc0de);
      break;
    case STOP_CODE:
      if (l->m.rip == to)
        return true;
      l->wrong = "a jump out of the runtime";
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
static void word_at(unsigned char *to, uint64_t v) {
  for (unsigned k = 0; k < 8; k++)
    to[k] = (unsigned char)(v >> 8 * k);
}
/* From the start of a process with these variables to its call of main. */
static bool begins(Linux *l, Disk *d, Needs needs, const char *const *variable) {
  static unsigned char text[CODE];
  Link links[8];
  uint32_t at[1] = {0}, past[1] = {0}, entry = 0;
  const char *opens = l->opens;
  const unsigned interrupted = l->interrupted;
  const DiskError refuses = l->refuses;
  Code c = {.text = text, .room = sizeof text, .links = links, .link_room = 8,
            .start = at, .end = past};
  memset(l, 0, sizeof *l);
  l->opens = opens;
  l->interrupted = interrupted;
  l->refuses = refuses;
  l->disk = d;
  if (!x64_runtime(&c, needs, OS_LINUX, 0, &entry, l->routine) || entry ||
      c.nlinks != 1) {
    l->wrong = "there is no such runtime";
    return false;
  }
  memcpy(l->code, c.text, c.size);
  l->main = c.size + 64;
  const uint32_t away = l->main - links[0].at - 4;
  for (unsigned k = 0; k < 4; k++)
    l->code[links[0].at + k] = (unsigned char)(away >> 8 * k);
  memset(l->stack, 0xa5, sizeof l->stack);
  /* One argument after the name, a null, the variables and a null. */
  unsigned char *words = l->stack + TOP - 256;
  word_at(words, 2);
  word_at(words + 8, TEXT_AT);
  word_at(words + 16, TEXT_AT);
  word_at(words + 24, 0);
  size_t n = 8, k = 0;
  for (; variable && variable[k]; k++) {
    word_at(words + 32 + 8 * k, TEXT_AT + n);
    strcpy((char *)l->text + n, variable[k]);
    n += strlen(variable[k]) + 1;
  }
  word_at(words + 32 + 8 * k, 0);
  l->m = (Emulated){.code = l->code, .size = c.size, .reach = reached,
                    .context = l};
  l->m.reg[SP] = STACK_AT + TOP - 256;
  if (!follow(l, l->main))
    return false;
  if (l->ignored != 3 || l->m.reg[SP] % 16 != 8 || l->m.reg[BP])
    l->wrong = "main is called in another state";
  return !l->wrong;
}
/* A call of a routine out of main. */
static uint64_t calls(Linux *l, unsigned which, uint64_t a, uint64_t b,
                      uint64_t c) {
  uint64_t kept[GENERAL_REGISTERS];
  static const unsigned char saved[] = {BX, BP, 12, 13, 14, 15};
  for (unsigned k = 0; k < GENERAL_REGISTERS; k++)
    if (k != SP && k != 15)
      l->m.reg[k] = UINT64_C(0x1234567800000000) + k;
  memcpy(kept, l->m.reg, sizeof kept);
  l->m.reg[DI] = a;
  l->m.reg[SI] = b;
  l->m.reg[DX] = c;
  l->m.valid = 0;
  l->m.reg[SP] -= 8;
  word_at(&l->stack[l->m.reg[SP] - STACK_AT], BACK);
  l->m.rip = l->routine[which];
  if (!follow(l, BACK))
    return 0;
  for (unsigned k = 0; k < sizeof saved; k++)
    if (l->m.reg[saved[k]] != kept[saved[k]])
      l->wrong = "a register of the caller is changed";
  if (l->m.reg[SP] != kept[SP])
    l->wrong = "the stack comes back at another place";
  return l->m.reg[AX];
}
static const char *const in_directory[] = {"PATH=/", "ERYDAN_STORE_DIR=/d/s",
                                           NULL};
/* What a request says, as its status and then its count. */
static const char *on_linux(Disk *d, const Ask *ask, unsigned *status,
                            unsigned *count) {
  static Linux l;
  static unsigned turn;
  const unsigned k = turn++; /* each form of the runtime in its turn */
  l.opens = "/d/s";
  l.interrupted = k % 3;
  l.refuses = NO_ERROR;
  const Needs needs = {.memory = true, .streams = true, .arguments = true,
                       .files = k & 1, .network = k >> 1 & 1, .store = true,
                       .mode = k >> 2 & 1 ? MODE_APPLICATION : MODE_RESULT};
  if (!begins(&l, d, needs, in_directory))
    return l.wrong;
  l.writable = !ask->commits;
  l.data_n = ask->commits ? SNAP : ask->expected;
  memset(l.data, 0xee, sizeof l.data);
  if (ask->commits)
    snapshot(l.data, ask->expected + 1);
  const uint64_t r =
      ask->commits
          ? calls(&l, ROUTINE_STORE_COMMIT, ask->expected, DATA_AT, SNAP)
          : calls(&l, ROUTINE_STORE_READ, DATA_AT, ask->expected, 0);
  *status = (unsigned)(r >> 32);
  *count = (unsigned)r;
  if (!l.wrong && !ask->commits && *status < MISSING &&
      memcmp(l.data, d->file[LIVE_FILE].bytes, *count))
    return "other bytes are read";
  return l.wrong;
}

/* macOS on ARM64. */
static int darwin_number(long r) {
  static const unsigned char number[DISK_ERRORS] = {
      [NO_FILE] = 2,     [INTERRUPTED_CALL] = 4, [DISK_ERROR] = 5,
      [WOULD_WAIT] = 35, [A_LINK] = 62,          [NO_DEVICE] = 6,
      [NO_SUCH_CALL] = 45, [NO_TERMINAL] = 25,   [NO_ARGUMENT] = 22,
      [DENIED] = 13};
  return number[-r];
}
static const char *arm_text(const ArmCall *c, uint64_t at) {
  for (unsigned n = 1; n < 64; n++) {
    const unsigned char *p = arm64_memory(c, at, n, false);
    if (!p || !p[n - 1])
      return (const char *)p;
  }
  return NULL;
}
static bool on_system(void *context, ArmCall *c) {
  enum { ALWAYS = 0x1020104 };
  Disk *d = context;
  const uint64_t *x = c->x;
  long got = 0;
  if (!strcmp(c->name, "_openat")) {
    /* The mode is on the stack, as all that is variable is there. */
    const char *name = arm_text(c, x[1]);
    const unsigned char *mode = arm64_memory(c, x[31], 4, false);
    const uint32_t flags = (uint32_t)x[2];
    if (!name || !mode)
      c->wrong = "a name that is not its own";
    else if ((int32_t)x[0] == -2) {
      if (strcmp(name, "/d/s") || flags != 0x1100100)
        c->wrong = "another directory is opened";
      got = DIRECTORY_FD;
    } else {
      if ((flags & ~0xa01u) != ALWAYS)
        c->wrong = "a file is opened with other flags";
      got = disk_open(d, (int)x[0], name,
                      (DiskOpen){flags & 1, flags & 0x200, flags & 0x800,
                                 mode[0] | (unsigned)mode[1] << 8});
    }
  } else if (!strcmp(c->name, "_fstat")) {
    unsigned char *to = arm64_memory(c, x[1], 144, true);
    bool regular = false;
    uint64_t size = 0;
    got = disk_look(d, (int32_t)x[0], &regular, &size);
    if (!to)
      c->wrong = "no room for what a file is";
    else if (!got) {
      memset(to, 0xa5, 144);
      to[4] = 0x80, to[5] = regular ? 0x81 : 0x21;
      word_at(to + 96, size);
    }
  } else if (!strcmp(c->name, "_read"))
    got = disk_read(d, (int32_t)x[0], arm64_memory(c, x[1], x[2], true), x[2]);
  else if (!strcmp(c->name, "_write") && (int32_t)x[0] >= FIRST_FD)
    got =
        disk_write(d, (int32_t)x[0], arm64_memory(c, x[1], x[2], false), x[2]);
  else if (!strcmp(c->name, "_close"))
    got = disk_close(d, (int32_t)x[0]);
  else if (!strcmp(c->name, "_flock")) {
    if ((int32_t)x[1] != 6)
      c->wrong = "a lock that waits";
    got = disk_lock(d, (int32_t)x[0]);
  } else if (!strcmp(c->name, "_fcntl")) {
    if ((int32_t)x[1] != 51)
      c->wrong = "another request";
    got = disk_settle(d, (int32_t)x[0], true);
  } else if (!strcmp(c->name, "_fsync"))
    got = disk_settle(d, (int32_t)x[0], false);
  else if (!strcmp(c->name, "_unlinkat") || !strcmp(c->name, "_renameat")) {
    const bool renames = c->name[1] == 'r';
    const char *name = arm_text(c, x[1]),
               *as = renames ? arm_text(c, x[3]) : "";
    if (!name || !as || (!renames && (int32_t)x[2]))
      c->wrong = "a name that is not its own";
    else
      got = renames ? disk_rename(d, (int32_t)x[0], name, (int32_t)x[2], as)
                    : disk_remove(d, (int32_t)x[0], name);
  } else
    return false;
  c->answer = got < 0 ? UINT64_MAX : (uint64_t)got;
  if (got < 0)
    c->error = darwin_number(got);
  return true;
}
static Program *program(const char *root, Error *e) {
  static Source sources[1 + STANDARD_MODULES];
  sources[0] = (Source){NULL, (const unsigned char *)root, strlen(root)};
  for (unsigned k = 0; k < STANDARD_MODULES; k++)
    sources[1 + k] = *standard_source(k);
  return compile_modules(sources, 1, e);
}
/* The program of a request, with its result as status * 1000 + count. It is made
   again only if the one before asked for something else. */
static const char *arm_object(const Ask *ask, Object *o) {
  static const char *const beside[] = {"", "import std::fs ", "import std::net ",
                                       "import std::fs import std::net "};
  static const char *const uses[] = {"", "+fs::read_file(b\"\",b).count",
                                     "+net::now()*0",
                                     "+fs::read_file(b\"\",b).count+net::now()*0"};
  static Object kept;
  static unsigned turn, expected = UINT32_MAX;
  static bool commits;
  if (expected != ask->expected || commits != ask->commits) {
    const unsigned k = turn++ % 4;
    char text[700];
    Error e;
    if (ask->commits)
      snprintf(text, sizeof text,
               "import std::store %sfn main(){let mut b=own(u8,56) "
               "b[0]=69u8 b[1]=83u8 b[2]=78u8 b[3]=65u8 b[4]=80u8 b[5]=49u8 "
               "b[6]=2u8 b[8]=1u8 b[16]=8u8 b[24]=%uu8 b[48]=%uu8 "
               "let r=store::commit(%u,b) "
               "cast(u64,cast(u8,r.status))*1000+r.count%s}",
               beside[k], ask->expected + 1, 0x41 + ask->expected,
               ask->expected, uses[k]);
    else
      snprintf(text, sizeof text,
               "import std::store %sfn main(){let mut b=own(u8,%u) "
               "let r=store::read(b) "
               "cast(u64,cast(u8,r.status))*1000+r.count%s}",
               beside[k], ask->expected, uses[k]);
    Program *p = program(text, &e);
    if (!p)
      return e.message;
    free_object(&kept);
    kept = (Object){0};
    const bool ok = emit_once(p, find_target("aarch64-macos"), &kept, &e);
    release(p);
    expected = ok ? ask->expected : UINT32_MAX;
    commits = ask->commits;
    if (!ok)
      return e.message;
  }
  *o = kept;
  return NULL;
}
static const char *on_arm(Disk *d, const Ask *ask, unsigned *status,
                          unsigned *count) {
  static ArmRun run;
  Object o;
  const char *no = arm_object(ask, &o);
  if (no)
    return no;
  run = (ArmRun){.environment = in_directory, .outside = on_system,
                 .context = d};
  unsigned v;
  if (!arm64_run(&o, &run))
    return run.wrong;
  if (run.status || sscanf(run.output[0], "%u", &v) != 1)
    return "it ends in another way";
  *status = v / 1000;
  *count = v % 1000;
  return NULL;
}

/* What holds after every request, and what was asked for. */
typedef const char *On(Disk *, const Ask *, unsigned *, unsigned *);
static const char *holds(On *on, const char *system, Disk *d, const Ask *ask) {
  const Disk before = *d;
  unsigned status = 99, count = 99;
  const char *why = on(d, ask, &status, &count);
  if (!why)
    why = d->wrong;
  for (unsigned k = 0; !why && k < DISK_FILES; k++)
    if (d->open[k])
      why = "a file is left open";
  if (!why && status != ask->status)
    why = "another status";
  if (!why && ask->calls && strcmp(d->calls, ask->calls))
    why = "other calls";
  const bool moved = ask->commits && (status == FINE || status == UNKNOWN_COMMIT);
  unsigned char want[SNAP];
  snapshot(want, ask->expected + 1);
  if (!why && (moved ? d->file[LIVE_FILE].n != SNAP ||
                           memcmp(d->file[LIVE_FILE].bytes, want, SNAP)
                     : memcmp(&d->file[LIVE_FILE], &before.file[LIVE_FILE],
                              sizeof before.file[LIVE_FILE])))
    why = "the live snapshot is another";
  if (!why && count != (status == FINE    ? SNAP
                        : status == SMALL ? ask->expected
                                          : 0))
    why = "another count";
  return why ? say(system, ask->what, d, why) : NULL;
}
/* Every call of a request in turn fails by an error of the disk and by a signal,
   and then as a flush does that the file system does not have. */
static const char *each_fails(On *on, const char *system, const Disk *from,
                              const Ask *ask, bool drive) {
  const size_t n = strlen(ask->calls);
  const char *const moves = strchr(ask->calls, 'm');
  for (unsigned k = 0; k < n; k++)
    for (DiskError how = INTERRUPTED_CALL; how < DISK_ERRORS; how++) {
      const char letter = ask->calls[k];
      if (how != INTERRUPTED_CALL && how != DISK_ERROR && letter != 'F')
        continue;
      Ask now = *ask;
      now.calls = NULL;
      const bool again = how == INTERRUPTED_CALL && strchr("lonkrw", letter),
                 stands_in = drive && letter == 'F' && how >= NO_SUCH_CALL &&
                             how <= NO_ARGUMENT;
      if (!again && !stands_in)
        now.status = moves && ask->calls + k > moves ? UNKNOWN_COMMIT : FAILED;
      Disk d = *from;
      d.fails = k + 1;
      d.how = how;
      const char *why = holds(on, system, &d, &now);
      if (why)
        return why;
      /* One that was there stays only if it could not be removed. */
      if (d.file[TMP_FILE].there &&
          (!from->file[TMP_FILE].there ||
           ask->calls + k > strchr(ask->calls, 'u')))
        return say(system, ask->what, &d, "the temporary file");
      if (stands_in && !strchr(d.calls, 'S'))
        return say(system, ask->what, &d, "nothing stands in for the flush");
    }
  return NULL;
}
static const char *followed(On *on, const char *system, bool drive) {
  static const Ask reads = {"a read", false, SPACE, FINE, "otrrc"},
                   exact = {"a read of all the room", false, SNAP, FINE,
                            "otrrc"},
                   small = {"a read without room", false, 10, SMALL, "otrrc"},
                   first = {"the first commit", true, 0, FINE, "ltkounwFcmFc"},
                   next = {"a commit", true, 1, FINE, "ltkotrcunwFcmFc"};
  const char *why = NULL;
  Disk none = {0}, one = {0}, d;
  live(&one, 1);
#define TRY(from, ...)                                                         \
  do {                                                                         \
    d = (from);                                                                \
    const Ask ask = {__VA_ARGS__};                                             \
    if (!why)                                                                  \
      why = holds(on, system, &d, &ask);                                       \
  } while (0)
  TRY(none, "a read of nothing", false, SPACE, MISSING, "o");
  /* macOS asks for the lock up to 8 times in all, Linux once. */
  Disk opening = none;
  opening.lost = 1;
  TRY(opening, "a racing first open of the writer lock", true, 0,
      drive ? FINE : FAILED, drive ? "lltkounwFcmFc" : "l");
  opening.lost = 7;
  TRY(opening, "the last attempt to open the writer lock", true, 0,
      drive ? FINE : FAILED, drive ? "lllllllltkounwFcmFc" : "l");
  opening.lost = 8;
  TRY(opening, "a writer lock that is never there", true, 0, FAILED,
      drive ? "llllllll" : "l");
  TRY(none, "a commit after none", true, 1, CONFLICT, "ltkoc");
  TRY(one, "a second first commit", true, 0, CONFLICT, "ltkotrcc");
  Disk other = one;
  other.held = true;
  TRY(other, "a commit beside another", true, 1, BUSY, "ltkc");
  const Ask *const plain[] = {&reads, &exact, &small, &next};
  for (unsigned k = 0; k < 4 && !why; k++)
    for (unsigned piece = 0; piece < 2 && !why; piece++) {
      Ask ask = *plain[k];
      d = one;
      d.piece = piece ? 7 : 0;
      if (piece)
        ask.calls = NULL;
      why = holds(on, system, &d, &ask);
    }
  /* What is not a snapshot, or not a file. */
  for (unsigned k = 0; k < 9 && !why; k++) {
    other = one;
    DiskFile *f = &other.file[LIVE_FILE];
    if (k < 4)
      f->bytes[8 * k]++; /* the mark, slots, room, generation */
    if (k == 3)
      f->bytes[24] = 0;
    if (k == 4)
      f->n = SNAP + 1;
    if (k == 5)
      f->n = 31;
    if (k == 6)
      f->n = 40;
    if (k == 7)
      f->regular = false;
    if (k == 8)
      f->closed = A_LINK;
    TRY(other, "a commit over what is no snapshot", true, 1, INVALID,
        k == 5 || k == 7 ? "ltkotcc" : k == 8 ? "ltkoc" : "ltkotrcc");
    if (k > 6)
      TRY(other, "a read of what is no file", false, SPACE, INVALID,
          k == 7 ? "otc" : "o");
  }
  static const struct {
    DiskError closed;
    unsigned status;
  } shut[] = {{A_LINK, INVALID}, {NO_DEVICE, INVALID}, {DENIED, FAILED}};
  for (unsigned k = 0; k < 3; k++) {
    other = one;
    other.file[LOCK_FILE].closed = shut[k].closed;
    TRY(other, "a lock that does not open", true, 1, shut[k].status, "l");
    other = one;
    other.file[LIVE_FILE].closed = shut[k].closed;
    TRY(other, "a live file that does not open", true, 1, shut[k].status,
        "ltkoc");
    TRY(other, "a read that does not open", false, SPACE, shut[k].status, "o");
  }
  other = one;
  other.file[LOCK_FILE] = (DiskFile){.there = true};
  TRY(other, "a lock that is no file", true, 1, INVALID, "ltc");
  /* A temporary file that a process left is gone afterwards. */
  Disk stale = one;
  stale.file[TMP_FILE] = (DiskFile){.there = true, .regular = true, .n = 9};
  TRY(stale, "a commit after a crash", true, 1, FINE, next.calls);
  if (!why && d.file[TMP_FILE].there)
    why = say(system, "a commit after a crash", &d, "the temporary file");
#undef TRY
  if (!why)
    why = each_fails(on, system, &one, &reads, drive);
  if (!why)
    why = each_fails(on, system, &none, &first, drive);
  if (!why)
    why = each_fails(on, system, &one, &next, drive);
  return why ? why : each_fails(on, system, &stale, &next, drive);
}
/* What the runtime for Linux makes of its environment, and of a proposal that is
   none, for which it asks the system nothing. */
static const char *environments(void) {
  static Linux l;
  static const struct {
    const char *variable[4], *opens;
    DiskError refuses;
    bool works;
  } cases[] = {
      {{NULL}, NULL, NO_ERROR, false},
      {{"ERYDAN_STORE_DIR="}, NULL, NO_ERROR, false},
      {{"ERYDAN_STORE_DIR"}, NULL, NO_ERROR, false},
      {{"ERYDAN_STORE_DIRS=/x", "XERYDAN_STORE_DIR=/x", "E"}, NULL, NO_ERROR,
       false},
      {{"ERYDAN_STORE_DIR=/y", "ERYDAN_STORE_DIR=/x"}, "/y", NO_ERROR, true},
      {{"", "ERYDAN_STORE_DIR=/y"}, "/y", NO_ERROR, true},
      {{"ERYDAN_STORE_DIR=/y"}, "/y", A_LINK, false}};
  const Needs needs = {.memory = true, .streams = true, .arguments = true,
                       .store = true, .mode = MODE_APPLICATION};
  const uint64_t failed = (uint64_t)FAILED << 32,
                 invalid = (uint64_t)INVALID << 32;
  for (unsigned k = 0; k < sizeof cases / sizeof *cases; k++) {
    Disk d = {0};
    live(&d, 1);
    l.opens = cases[k].opens;
    l.refuses = cases[k].refuses;
    l.interrupted = 0;
    if (!begins(&l, &d, needs, cases[k].variable))
      return say("linux", "an environment", &d, l.wrong);
    l.data_n = SPACE;
    l.writable = true;
    uint64_t r = calls(&l, ROUTINE_STORE_READ, DATA_AT, SPACE, 0);
    if (l.wrong || r != (cases[k].works ? SNAP : failed) ||
        (!cases[k].works && d.count) || l.opened != (cases[k].opens != NULL))
      return say("linux", "an environment", &d, "another answer");
    d.count = 0;
    l.data_n = SNAP;
    snapshot(l.data, 2);
    r = calls(&l, ROUTINE_STORE_COMMIT, 1, DATA_AT, SNAP);
    if (l.wrong || d.wrong || r != (cases[k].works ? SNAP : failed))
      return say("linux", "a commit in an environment", &d, "another answer");
  }
  Disk d = {0};
  live(&d, 1);
  for (unsigned k = 0; k < SNAP + 3; k++) {
    /* A shorter one, then another generation, and after the last there is none. */
    snapshot(l.data, k == SNAP ? 3 : k == SNAP + 1 ? 1 : k > SNAP ? 0 : 2);
    l.data_n = k < SNAP ? k : SNAP;
    const uint64_t r = calls(&l, ROUTINE_STORE_COMMIT,
                             k > SNAP + 1 ? UINT64_MAX : 1, DATA_AT, l.data_n);
    if (l.wrong || d.count || r != invalid)
      return say("linux", "a proposal that is none", &d,
                 l.wrong ? l.wrong : "another answer");
  }
  return NULL;
}
const char *stores_followed(void) {
  const char *why = environments();
  if (!why)
    why = followed(on_linux, "x86_64-linux", false);
  return why ? why : followed(on_arm, "aarch64-macos", true);
}
