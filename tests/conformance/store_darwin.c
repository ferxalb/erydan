/* Runs the exact x86_64-macos store_part machine code against controlled
   libSystem fakes to verify post-replacement UnknownCommit and pre-replacement
   failure transitions without adding any test hook to the runtime. */
#include "backend/native/x64/x64.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#define REQUIRE(c)                                                             \
  do {                                                                         \
    if (!(c)) {                                                                \
      fprintf(stderr, "store_darwin failed at line %d: %s\n", __LINE__, #c);   \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
enum { STATE = 0x130, FAKE_DIR = 10, FAKE_LOCK = 11, FAKE_LIVE = 12,
       FAKE_TMP = 13 };
static uint64_t state[STATE / 8];
static uint64_t *state_ptr = state;
static uint64_t slots[4];
static int err_val;
static bool live_exists, lock_busy, fail_tmp_fsync, fail_rename,
    fail_dir_fsync, fail_lock_close;
static unsigned lock_lost, lock_opens; /* opens of the lock that find none */
static bool did_rename, did_unlink_tmp;
static int no_full;              /* the error of every F_FULLFSYNC, or 0 */
static unsigned fulls, plains;   /* how often each was asked */
static unsigned char live_hdr[32];
static uint64_t live_size;
static size_t live_pos;
static int *fake_errno(void) { return &err_val; }
static int fake_openat(int dir, const char *path, int flags, ...) {
  (void)flags;
  REQUIRE(dir == FAKE_DIR);
  if (!strcmp(path, "snapshot.lock")) {
    if (lock_opens++ < lock_lost) {
      err_val = ENOENT;
      return -1;
    }
    return FAKE_LOCK;
  }
  if (!strcmp(path, "snapshot.ery")) {
    if (!live_exists) {
      err_val = ENOENT;
      return -1;
    }
    live_pos = 0;
    return FAKE_LIVE;
  }
  if (!strcmp(path, "snapshot.tmp"))
    return FAKE_TMP;
  err_val = ENOENT;
  return -1;
}
static int fake_fstat(int fd, struct stat *st) {
  memset(st, 0, sizeof *st);
  st->st_mode = S_IFREG | 0600;
  st->st_size = fd == FAKE_LIVE ? (off_t)live_size : 0;
  return 0;
}
static int fake_flock(int fd, int op) {
  REQUIRE(fd == FAKE_LOCK && op == 6);
  if (lock_busy) {
    err_val = EWOULDBLOCK;
    return -1;
  }
  return 0;
}
static ssize_t fake_read(int fd, void *buf, size_t n) {
  REQUIRE(fd == FAKE_LIVE);
  if (live_pos >= sizeof live_hdr)
    return 0;
  size_t take = sizeof live_hdr - live_pos;
  if (take > n)
    take = n;
  memcpy(buf, live_hdr + live_pos, take);
  live_pos += take;
  return (ssize_t)take;
}
static ssize_t fake_write(int fd, const void *buf, size_t n) {
  (void)buf;
  REQUIRE(fd == FAKE_TMP);
  return (ssize_t)n;
}
static bool aligned(const void *frame) {
  return (uintptr_t)frame % 16 == 0;
}
static int synced(int fd) {
  if (fd == FAKE_TMP && fail_tmp_fsync) {
    err_val = EIO;
    return -1;
  }
  if (fd == FAKE_DIR && fail_dir_fsync) {
    err_val = EIO;
    return -1;
  }
  return 0;
}
static int fake_fsync(int fd) {
  REQUIRE(aligned(__builtin_frame_address(0)));
  plains++;
  return synced(fd);
}
static int fake_fcntl(int fd, int what, ...) {
  REQUIRE(aligned(__builtin_frame_address(0)) && what == F_FULLFSYNC);
  fulls++;
  if (no_full) {
    err_val = no_full;
    return -1;
  }
  return synced(fd);
}
static int fake_unlinkat(int dir, const char *path, int flags) {
  REQUIRE(dir == FAKE_DIR && !strcmp(path, "snapshot.tmp") && !flags);
  did_unlink_tmp = true;
  err_val = ENOENT;
  return -1;
}
static int fake_renameat(int od, const char *op, int nd, const char *np) {
  REQUIRE(od == FAKE_DIR && nd == FAKE_DIR && !strcmp(op, "snapshot.tmp") &&
          !strcmp(np, "snapshot.ery"));
  if (fail_rename) {
    err_val = EIO;
    return -1;
  }
  did_rename = true;
  return 0;
}
static int fake_close(int fd) {
  if (fd == FAKE_LOCK && fail_lock_close) {
    err_val = EIO;
    return -1;
  }
  return 0;
}
static void fake_exit(int s) { exit(s ? s : 1); }
static int fake_sigaction(int s, const void *a, void *b) {
  (void)s, (void)a, (void)b;
  return 0;
}
typedef void (*Fn)(void);
static Fn target_for(uint32_t ext) {
  switch (ext) {
  case EXTERNAL_ERRNO:
    return (Fn)fake_errno;
  case EXTERNAL_OPENAT:
    return (Fn)fake_openat;
  case EXTERNAL_FSTAT:
    return (Fn)fake_fstat;
  case EXTERNAL_FLOCK:
    return (Fn)fake_flock;
  case EXTERNAL_READ:
    return (Fn)fake_read;
  case EXTERNAL_WRITE:
    return (Fn)fake_write;
  case EXTERNAL_MMAP:
  case EXTERNAL_MUNMAP:
    return (Fn)fake_close;
  case EXTERNAL_FSYNC:
    return (Fn)fake_fsync;
  case EXTERNAL_FCNTL:
    return (Fn)fake_fcntl;
  case EXTERNAL_UNLINKAT:
    return (Fn)fake_unlinkat;
  case EXTERNAL_RENAMEAT:
    return (Fn)fake_renameat;
  case EXTERNAL_CLOSE:
    return (Fn)fake_close;
  case EXTERNAL_EXIT:
    return (Fn)fake_exit;
  case EXTERNAL_SIGACTION:
    return (Fn)fake_sigaction;
  default:
    return NULL;
  }
}
static uint64_t call_commit(void *fn, uint64_t exp, const unsigned char *buf,
                            size_t n) {
  register uint64_t r_exp __asm__("rdi") = exp;
  register const unsigned char *r_buf __asm__("rsi") = buf;
  register size_t r_n __asm__("rdx") = n;
  register void *r_fn __asm__("r11") = fn;
  register uint64_t out __asm__("rax");
  __asm__ volatile("push %%r15\n"
                   "sub $8, %%rsp\n"
                   "mov %[st], %%r15\n"
                   "call *%%r11\n"
                   "add $8, %%rsp\n"
                   "pop %%r15\n"
                   : "=a"(out), "+r"(r_exp), "+r"(r_buf), "+r"(r_n), "+r"(r_fn)
                   : [st] "m"(state_ptr)
                   : "rcx", "r8", "r9", "r10", "memory");
  return out;
}
static void put_le(unsigned char *p, size_t at, uint64_t v) {
  for (unsigned k = 0; k < 8; k++)
    p[at + k] = (unsigned char)(v >> (k * 8));
}
static void reset(void) {
  live_exists = false;
  lock_busy = false;
  lock_lost = 0;
  lock_opens = 0;
  fail_tmp_fsync = false;
  fail_rename = false;
  fail_dir_fsync = false;
  fail_lock_close = false;
  did_rename = false;
  did_unlink_tmp = false;
  no_full = 0;
  fulls = plains = 0;
  slots[2] = FAKE_DIR;
  state[0x128 / 8] = (uint64_t)slots;
}
int main(void) {
  unsigned char raw[16384];
  Link links[256];
  uint32_t starts[1] = {0}, ends[1] = {0}, entry = 0, routine[ROUTINES] = {0};
  Code c = {.text = raw, .room = sizeof raw, .links = links, .link_room = 256,
            .start = starts, .end = ends};
  Needs needs = {.memory = true, .streams = true, .arguments = true,
                 .mode = MODE_APPLICATION, .store = true};
  REQUIRE(x64_runtime(&c, needs, OS_MACOS, 0, &entry, routine));
  enum { ROOM = 1 << 16, THROUGH = 14 };
  unsigned char *code = mmap(NULL, ROOM, PROT_READ | PROT_WRITE,
                             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  REQUIRE(code != MAP_FAILED);
  uint32_t jump = (c.size + 15) / 16 * 16;
  REQUIRE(jump + c.nlinks * THROUGH <= ROOM);
  memcpy(code, c.text, c.size);
  for (uint32_t k = 0; k < c.nlinks; k++, jump += THROUGH) {
    uint32_t ext = LINK_EXTERNAL(0) - c.links[k].target;
    if (ext >= EXTERNALS)
      continue;
    Fn fn = target_for(ext);
    REQUIRE(fn);
    uint32_t away = jump - c.links[k].at - 4;
    memcpy(code + c.links[k].at, &away, 4);
    memcpy(code + jump, "\xff\x25\0\0\0\0", 6);
    uint64_t addr = (uint64_t)fn;
    memcpy(code + jump + 6, &addr, 8);
  }
  REQUIRE(!mprotect(code, ROOM, PROT_READ | PROT_EXEC));
  void *commit_fn = code + routine[ROUTINE_STORE_COMMIT];
  unsigned char snap[56] = {0};
  put_le(snap, 0, UINT64_C(0x00023150414e5345));
  put_le(snap, 8, 1);
  put_le(snap, 16, 8);
  put_le(snap, 24, 1);
  /* 1. Happy path -> STORE_OK | 56 */
  reset();
  REQUIRE(call_commit(commit_fn, 0, snap, sizeof snap) == 56 && did_rename);
  /* 2. Contended lock -> STORE_BUSY */
  reset();
  lock_busy = true;
  REQUIRE(call_commit(commit_fn, 0, snap, sizeof snap) ==
              ((uint64_t)STORE_BUSY << 32) &&
          !did_rename);
  /* A first creation that races is asked for again, up to 8 times in all. */
  for (unsigned lost = 1; lost < 8; lost += 6) {
    reset();
    lock_lost = lost;
    REQUIRE(call_commit(commit_fn, 0, snap, sizeof snap) == 56 && did_rename &&
            lock_opens == lost + 1);
  }
  reset();
  lock_lost = 100; /* a directory that is gone */
  REQUIRE(call_commit(commit_fn, 0, snap, sizeof snap) ==
              ((uint64_t)STORE_FAILED << 32) &&
          !did_rename && !did_unlink_tmp && lock_opens == 8);
  /* 3. fsync(tmp_fd) failure before rename -> STORE_FAILED, unlinks tmp */
  reset();
  fail_tmp_fsync = true;
  REQUIRE(call_commit(commit_fn, 0, snap, sizeof snap) ==
              ((uint64_t)STORE_FAILED << 32) &&
          !did_rename && did_unlink_tmp);
  /* 4. renameat failure -> STORE_FAILED, unlinks tmp */
  reset();
  fail_rename = true;
  REQUIRE(call_commit(commit_fn, 0, snap, sizeof snap) ==
              ((uint64_t)STORE_FAILED << 32) &&
          !did_rename && did_unlink_tmp);
  /* 5. fsync(dirfd) failure after rename -> STORE_UNKNOWN_COMMIT */
  reset();
  fail_dir_fsync = true;
  REQUIRE(call_commit(commit_fn, 0, snap, sizeof snap) ==
              ((uint64_t)STORE_UNKNOWN_COMMIT << 32) &&
          did_rename);
  /* 6. close(lock_fd) failure after rename + dir fsync -> STORE_UNKNOWN_COMMIT */
  reset();
  fail_lock_close = true;
  REQUIRE(call_commit(commit_fn, 0, snap, sizeof snap) ==
              ((uint64_t)STORE_UNKNOWN_COMMIT << 32) &&
          did_rename);
  /* 7. Corrupt live header -> STORE_INVALID */
  reset();
  live_exists = true;
  live_size = sizeof snap;
  memset(live_hdr, 0xaa, sizeof live_hdr);
  REQUIRE(call_commit(commit_fn, 0, snap, sizeof snap) ==
              ((uint64_t)STORE_INVALID << 32) &&
          !did_rename);
  /* 8. Generation mismatch -> STORE_CONFLICT */
  reset();
  live_exists = true;
  live_size = sizeof snap;
  memcpy(live_hdr, snap, sizeof live_hdr);
  REQUIRE(call_commit(commit_fn, 0, snap, sizeof snap) ==
              ((uint64_t)STORE_CONFLICT << 32) &&
          !did_rename);
  /* 9. Both are flushed to the drive, and by fsync only where there is no such
     call. Every other error is one of the commit. */
  reset();
  REQUIRE(call_commit(commit_fn, 0, snap, sizeof snap) == 56 && fulls == 2 &&
          !plains);
  for (int error = 1; error < 110; error++) {
    const bool none = error == ENOTSUP || error == ENOTTY || error == EINVAL;
    reset();
    no_full = error;
    REQUIRE(call_commit(commit_fn, 0, snap, sizeof snap) ==
            (none ? 56 : (uint64_t)STORE_FAILED << 32));
    REQUIRE(did_rename == none && fulls == (none ? 2u : 1u) &&
            plains == (none ? 2u : 0u));
  }
  /* 10. Where fsync takes its place, its errors count too. */
  reset();
  no_full = ENOTSUP;
  fail_dir_fsync = true;
  REQUIRE(call_commit(commit_fn, 0, snap, sizeof snap) ==
              ((uint64_t)STORE_UNKNOWN_COMMIT << 32) &&
          did_rename && plains == 2);
  munmap(code, ROOM);
  return 0;
}
