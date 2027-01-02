/* The source of the runtime of std::store (ADR 038) for two systems: the words
   in arm64/store.c for macOS on ARM64, and the bytes in x64/store_linux.c for
   Linux on x86-64. No build compiles this file. It is here so that both can be
   read and made again, with Clang:

     clang -target arm64-apple-macos13 -ffixed-x18 COMMON
     clang -target x86_64-linux-gnu -mno-red-zone COMMON

   where COMMON is
     -std=gnu17 -Os -ffreestanding -fno-builtin -fno-jump-tables
     -mgeneral-regs-only -fno-pic -fno-stack-protector
     -fno-asynchronous-unwind-tables -fno-unwind-tables
     -fno-optimize-sibling-calls -c

   Another version of it may choose others. What counts is what is there, whose
   digests compiler/backend/check/runtimes.c knows.

   What a caller may rely on is what driver/store.c does, which is the reference.
   The directory is opened once, before main, and its descriptor is kept in the
   state. A result is a StoreOutcome above OUTCOME_SHIFT and a count below it. */
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef __SIZE_TYPE__ size;
#define HELPER static inline __attribute__((always_inline))
#define BODY static __attribute__((used, noinline))
#ifdef __APPLE__
int *__error(void);
long read(int, void *, size);
long write(int, const void *, size);
int close(int);
int openat(int, const char *, int, ...);
int fstat(int, void *);
int sigaction(int, const void *, void *);
int flock(int, int);
int fcntl(int, int, ...);
int fsync(int);
int unlinkat(int, const char *, int);
int renameat(int, const char *, int, const char *);
typedef struct {
  u8 before[0x128];
  int directory; /* the word that the other parts leave at 0 */
  int unused;
  u8 frame[16];
  u64 argc;
  char **argv;
} State;
_Static_assert(__builtin_offsetof(State, argc) == 0x140, "the first part");
/* The state is in x24. A routine gives its result in x8, and C in x0. */
#define ROUTINE(name)                                                          \
  __attribute__((naked, used)) void name(void) {                               \
    __asm__("stp x29, x30, [sp, #-16]!\n"                                      \
            "mov x3, x24\n"                                                    \
            "bl _" #name "_body\n"                                             \
            "mov x8, x0\n"                                                     \
            "ldp x29, x30, [sp], #16\n"                                        \
            "ret");                                                            \
  }
enum {
  ENOENT = 2,
  EINTR = 4,
  ENXIO = 6,
  EINVAL = 22,
  ENOTTY = 25,
  EAGAIN = 35,
  ENOTSUP = 45,
  ELOOP = 62,
  HERE = -2,
  DIRECTORY = 0x1100100, /* O_DIRECTORY, O_NOFOLLOW and O_CLOEXEC */
  /* O_NOFOLLOW, O_NONBLOCK, O_NOCTTY and O_CLOEXEC */
  TO_READ = 0x1020104,
  TO_LOCK = TO_READ | 0x201,  /* and O_WRONLY and O_CREAT */
  TO_CREATE = TO_LOCK | 0x800 /* and O_EXCL */
};
typedef union {
  u64 aligned[18];
  struct {
    u32 device;
    unsigned short mode;
  };
  struct {
    u8 before[96];
    long long size;
  };
} Status;
/* The calls of the system, whose error is below 0. */
#define CALLED(call)                                                           \
  ({                                                                           \
    const long got = (call);                                                   \
    got < 0 ? -(long)*__error() : got;                                         \
  })
HELPER long open_(int at, const char *name, int flags) {
  return CALLED(openat(at, name, flags, 0600));
}
HELPER long read_(int fd, void *to, u64 n) { return CALLED(read(fd, to, n)); }
HELPER long write_(int fd, const void *from, u64 n) {
  return CALLED(write(fd, from, n));
}
HELPER long flock_(int fd, int how) { return CALLED(flock(fd, how)); }
HELPER long unlink_(int at, const char *name) {
  return CALLED(unlinkat(at, name, 0));
}
/* fsync leaves the bytes in the cache of the drive. It stands in for the flush
   only where a file system has none, as it could hide any other error. */
static __attribute__((noinline)) int settled(int fd) {
  const long said = CALLED(fcntl(fd, 51));
  if (said != -ENOTSUP && said != -ENOTTY && said != -EINVAL)
    return !said;
  return !fsync(fd);
}
HELPER char **environment(const State *state) {
  return state->argv + state->argc + 1;
}
/* In place of `ignore` and `quiet`: a write to a pipe without a reader, or past
   the limit of a file, gives an answer. */
HELPER void quiet(void) {
  volatile u64 how[2];
  how[0] = 1;
  how[1] = 0;
  sigaction(13, (const void *)how, 0);
  sigaction(25, (const void *)how, 0);
}
#else
typedef struct {
  u8 before[0x24];
  int directory; /* the word that the other parts leave at 0 */
  u8 marks[0x100];
  u64 *first; /* the stack pointer at the start, where the count is */
} State;
_Static_assert(__builtin_offsetof(State, first) == 0x128, "the first part");
/* The state is in r15. */
#define ROUTINE(name)                                                          \
  __attribute__((naked, used)) void name(void) {                               \
    __asm__("mov %r15, %rcx\n"                                                 \
            "jmp " #name "_body");                                             \
  }
enum {
  ENOENT = 2,
  EINTR = 4,
  ENXIO = 6,
  EAGAIN = 11,
  ELOOP = 40,
  HERE = -100,
  DIRECTORY = 0xb0000, /* O_DIRECTORY, O_NOFOLLOW and O_CLOEXEC */
  /* O_NOFOLLOW, O_NONBLOCK, O_NOCTTY and O_CLOEXEC */
  TO_READ = 0xa0900,
  TO_LOCK = TO_READ | 0x41,  /* and O_WRONLY and O_CREAT */
  TO_CREATE = TO_LOCK | 0x80 /* and O_EXCL */
};
typedef union {
  u64 aligned[18];
  struct {
    u8 before[24];
    u32 mode;
  };
  struct {
    u8 before2[48];
    long long size;
  };
} Status;
HELPER long kernel(long number, long a, long b, long c, long d) {
  register long d_ __asm__("r10") = d;
  long got;
  __asm__ volatile("syscall"
                   : "=a"(got)
                   : "a"(number), "D"(a), "S"(b), "d"(c), "r"(d_)
                   : "rcx", "r11", "memory");
  return got;
}
HELPER long open_(int at, const char *name, int flags) {
  return kernel(257, at, (long)name, flags, 0600);
}
HELPER long read_(int fd, void *to, u64 n) {
  return kernel(0, fd, (long)to, (long)n, 0);
}
HELPER long write_(int fd, const void *from, u64 n) {
  return kernel(1, fd, (long)from, (long)n, 0);
}
HELPER int close(int fd) { return (int)kernel(3, fd, 0, 0, 0); }
HELPER int fstat(int fd, void *to) {
  return (int)kernel(5, fd, (long)to, 0, 0);
}
HELPER long flock_(int fd, int how) { return kernel(73, fd, how, 0, 0); }
HELPER int settled(int fd) { return !kernel(74, fd, 0, 0, 0); }
HELPER long unlink_(int at, const char *name) {
  return kernel(263, at, (long)name, 0, 0);
}
HELPER int renameat(int from, const char *name, int to, const char *as) {
  return (int)kernel(264, from, (long)name, to, (long)as);
}
HELPER char **environment(const State *state) {
  return (char **)state->first + 1 + *state->first + 1;
}
HELPER void quiet(void) {} /* the entry did */
#endif
enum { OK, MISSING, SMALL, BUSY, CONFLICT, INVALID, FAILED, UNKNOWN };
#define SAY(what) ((u64)(what) << 32)
/* The names are made on the stack, as a runtime has no data of its own. */
typedef struct {
  volatile u64 letters[2];
} Name;
#define EIGHT(a, b, c, d, e, f, g, h)                                          \
  ((u64)(a) | (u64)(b) << 8 | (u64)(c) << 16 | (u64)(d) << 24 |                \
   (u64)(e) << 32 | (u64)(f) << 40 | (u64)(g) << 48 | (u64)(h) << 56)
#define SNAPSHOT EIGHT('s', 'n', 'a', 'p', 's', 'h', 'o', 't')
#define LIVE EIGHT('.', 'e', 'r', 'y', 0, 0, 0, 0)
#define LOCK EIGHT('.', 'l', 'o', 'c', 'k', 0, 0, 0)
#define TMP EIGHT('.', 't', 'm', 'p', 0, 0, 0, 0)
static __attribute__((noinline)) long opened(int at, u64 ending, int flags) {
  Name name;
  name.letters[0] = SNAPSHOT;
  name.letters[1] = ending;
  long fd;
  do
    fd = open_(at, (const char *)name.letters, flags);
  while (fd == -EINTR);
  return fd;
}
/* What it means that a file of the store did not open. */
HELPER u32 unopened(long error) {
  return error == -ELOOP || error == -ENXIO ? INVALID : FAILED;
}
/* The generation that a header says, or 0 if it is none for so many bytes. */
static __attribute__((noinline)) u64 generation(const u8 *p, u64 n) {
  const u64 *const word = (const u64 *)p;
  if (n < 48 || word[0] != 0x00023150414e5345)
    return 0;
  const u64 slots = word[1], room = word[2], payload = n - 32;
  if (!slots || !room || room > payload - 16)
    return 0;
  const u64 stride = 16 + room;
  return payload / stride == slots && payload % stride == 0 ? word[3] : 0;
}
/* Before main: opens the directory that ERYDAN_STORE_DIR names. */
ROUTINE(store_ready)
BODY void store_ready_body(u64 a, u64 b, u64 c, State *state) {
  (void)a, (void)b, (void)c;
  quiet();
  state->directory = -1;
  for (char **at = environment(state); *at; at++) {
    /* "ERYDAN_STORE_DIR=", byte by byte as the text may end before */
    volatile u64 is[2];
    is[0] = EIGHT('E', 'R', 'Y', 'D', 'A', 'N', '_', 'S');
    is[1] = EIGHT('T', 'O', 'R', 'E', '_', 'D', 'I', 'R');
    const u8 *const text = (const u8 *)*at;
    u32 k = 0;
    while (k < 16 && text[k] == ((volatile u8 *)is)[k])
      k++;
    if (k < 16 || text[16] != '=')
      continue;
    if (text[17]) {
      long fd;
      do
        fd = open_(HERE, (const char *)text + 17, DIRECTORY);
      while (fd == -EINTR);
      if (fd >= 0)
        state->directory = (int)fd;
    }
    return; /* the first is the one that getenv gives */
  }
}
ROUTINE(store_read)
BODY u64 store_read_body(u8 *to, u64 room, u64 unused, const State *state) {
  (void)unused;
  const int at = state->directory;
  if (at < 0)
    return SAY(FAILED);
  const long fd = opened(at, LIVE, TO_READ);
  if (fd < 0)
    return SAY(fd == -ENOENT ? MISSING : unopened(fd));
  Status status;
  u32 why = OK;
  u64 n = 0;
  if (fstat((int)fd, &status))
    why = FAILED;
  else if ((status.mode & 0xf000) != 0x8000)
    why = INVALID;
  while (!why) {
    u8 past; /* with no room left, whether there was more */
    const u64 left = room - n;
    const long got = read_((int)fd, left ? to + n : &past, left ? left : 1);
    if (got == -EINTR)
      continue;
    if (!got)
      break;
    if (got < 0) {
      why = FAILED;
      n = 0;
    } else if (!left)
      why = SMALL;
    else
      n += (u64)got;
  }
  if (close((int)fd) && !why) {
    why = FAILED;
    n = 0;
  }
  return SAY(why) | n;
}
/* The generation of the live snapshot, 0 if there is none, or why not. */
HELPER u32 current(int at, u64 *is) {
  *is = 0;
  const long fd = opened(at, LIVE, TO_READ);
  if (fd < 0)
    return fd == -ENOENT ? OK : unopened(fd);
  Status status;
  u64 head[4];
  u32 why = OK, n = 0;
  if (fstat((int)fd, &status))
    why = FAILED;
  else if ((status.mode & 0xf000) != 0x8000 || status.size < 32)
    why = INVALID;
  while (!why && n < 32) {
    const long got = read_((int)fd, (u8 *)head + n, 32 - n);
    if (got == -EINTR)
      continue;
    if (got < 0)
      why = FAILED;
    else if (!got)
      why = INVALID;
    else
      n += (u32)got;
  }
  if (close((int)fd) && !why)
    why = FAILED;
  if (!why && !(*is = generation((const u8 *)head, (u64)status.size)))
    why = INVALID;
  return why;
}
/* Writes the next snapshot beside the live one and puts it in its place. */
HELPER u32 replaced(int at, const u8 *from, u64 n) {
  Name tmp, live;
  tmp.letters[0] = live.letters[0] = SNAPSHOT;
  tmp.letters[1] = TMP;
  live.letters[1] = LIVE;
  const char *const made = (const char *)tmp.letters;
  const long stale = unlink_(at, made);
  if (stale && stale != -ENOENT)
    return FAILED;
  const long fd = opened(at, TMP, TO_CREATE);
  if (fd < 0)
    return FAILED;
  int fine = 1;
  for (u64 done = 0; fine && done < n;) {
    const long put = write_((int)fd, from + done, n - done);
    if (put > 0)
      done += (u64)put;
    else
      fine = put == -EINTR;
  }
  if (fine)
    fine = settled((int)fd);
  if (close((int)fd))
    fine = 0;
  if (!fine || renameat(at, made, at, (const char *)live.letters)) {
    unlink_(at, made);
    return FAILED;
  }
  return settled(at) ? OK : UNKNOWN;
}
ROUTINE(store_commit)
BODY u64 store_commit_body(u64 expected, const u8 *from, u64 n,
                           const State *state) {
  if (expected == ~(u64)0 || generation(from, n) != expected + 1)
    return SAY(INVALID);
  const int at = state->directory;
  if (at < 0)
    return SAY(FAILED);
  long lock = opened(at, LOCK, TO_LOCK);
#ifdef __APPLE__
  /* A racing first creation passes at once. A directory that is gone does not. */
  for (u32 tries = 1; lock == -ENOENT && tries < 8; tries++)
    lock = opened(at, LOCK, TO_LOCK);
#endif
  if (lock < 0)
    return SAY(unopened(lock));
  Status status;
  u64 is;
  u32 why;
  long held;
  if (fstat((int)lock, &status))
    why = FAILED;
  else if ((status.mode & 0xf000) != 0x8000)
    why = INVALID;
  else {
    do
      held = flock_((int)lock, 6); /* LOCK_EX and LOCK_NB */
    while (held == -EINTR);
    if (held)
      why = held == -EAGAIN ? BUSY : FAILED;
    else if (!(why = current(at, &is)))
      why = is != expected ? CONFLICT : replaced(at, from, n);
  }
  if (close((int)lock) && !why)
    why = UNKNOWN;
  return why ? SAY(why) : n;
}
