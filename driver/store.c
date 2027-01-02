#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include "store.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
static uint64_t word_le(const unsigned char *p, size_t at) {
  uint64_t v = 0;
  for (unsigned k = 0; k < 8; k++)
    v |= (uint64_t)p[at + k] << (k * 8);
  return v;
}
static bool header_ok(const unsigned char *p, uint64_t n, uint64_t *gen) {
  if (n < 32 || word_le(p, 0) != UINT64_C(0x00023150414e5345))
    return false;
  const uint64_t slots = word_le(p, 8), room = word_le(p, 16),
                 g = word_le(p, 24), payload = n - 32;
  if (!slots || !room || !g || payload < 16 || room > payload - 16)
    return false;
  const uint64_t stride = 16 + room;
  if (payload / stride != slots || payload % stride != 0)
    return false;
  *gen = g;
  return true;
}
static int open_rel(int dirfd, const char *name, int flags, mode_t mode) {
  int fd;
  do
    fd = openat(dirfd, name,
                flags | O_NOFOLLOW | O_NONBLOCK | O_NOCTTY | O_CLOEXEC, mode);
  while (fd < 0 && errno == EINTR);
  return fd;
}
/* Whether the file is on its disk. fsync of macOS leaves the bytes in the cache
   of the drive, so the drive is asked to flush it. fsync takes its place only
   where a file system has no such call, as it could hide any other error. */
static bool settled(int fd) {
#ifdef F_FULLFSYNC
  if (!fcntl(fd, F_FULLFSYNC))
    return true;
  if (errno != ENOTSUP && errno != ENOTTY && errno != EINVAL)
    return false;
#endif
  return !fsync(fd);
}
static StoreMoved store_read(void *ctx, unsigned char *to, size_t n) {
  const int dirfd = *(const int *)ctx;
  if (dirfd < 0)
    return (StoreMoved){STORE_FAILED, 0};
  const int fd = open_rel(dirfd, "snapshot.ery", O_RDONLY, 0);
  if (fd < 0)
    return (StoreMoved){errno == ENOENT                    ? STORE_MISSING
                        : errno == ELOOP || errno == ENXIO ? STORE_INVALID
                                                           : STORE_FAILED,
                        0};
  StoreMoved said = {STORE_OK, 0};
  struct stat st;
  if (fstat(fd, &st))
    said.outcome = STORE_FAILED;
  else if (!S_ISREG(st.st_mode))
    said.outcome = STORE_INVALID;
  while (said.outcome == STORE_OK) {
    unsigned char past;
    const size_t room = n - (size_t)said.count;
    const ssize_t got = read(fd, room ? to + said.count : &past, room ? room : 1);
    if (got < 0 && errno == EINTR)
      continue;
    if (!got)
      break;
    if (got < 0) {
      said = (StoreMoved){STORE_FAILED, 0};
      break;
    }
    if (!room) {
      said.outcome = STORE_SMALL;
      break;
    }
    said.count += (uint64_t)got;
  }
  if (close(fd) && said.outcome == STORE_OK)
    said = (StoreMoved){STORE_FAILED, 0};
  return said;
}
/* macOS can answer ENOENT to a creating open that races another first one, and
   the next attempt finds the file. A directory that is gone keeps that answer,
   so the attempts are few and the commit then fails. */
static int open_lock(int dirfd) {
  int fd = open_rel(dirfd, "snapshot.lock", O_WRONLY | O_CREAT, 0600);
#ifdef __APPLE__
  for (int tries = 1; fd < 0 && errno == ENOENT && tries < 8; tries++)
    fd = open_rel(dirfd, "snapshot.lock", O_WRONLY | O_CREAT, 0600);
#endif
  return fd;
}
static StoreMoved store_commit(void *ctx, uint64_t expected,
                               const unsigned char *from, size_t n) {
  uint64_t prop = 0;
  if (expected == UINT64_MAX || !header_ok(from, n, &prop) ||
      prop != expected + 1)
    return (StoreMoved){STORE_INVALID, 0};
  const int dirfd = *(const int *)ctx;
  if (dirfd < 0)
    return (StoreMoved){STORE_FAILED, 0};
  const int lock_fd = open_lock(dirfd);
  if (lock_fd < 0)
    return (StoreMoved){errno == ELOOP || errno == ENXIO ? STORE_INVALID
                                                         : STORE_FAILED,
                        0};
  int live_fd = -1, tmp_fd = -1;
  bool made = false, moved = false;
  StoreOutcome why = STORE_FAILED;
  struct stat st;
  if (fstat(lock_fd, &st))
    goto out;
  if (!S_ISREG(st.st_mode)) {
    why = STORE_INVALID;
    goto out;
  }
  int rc;
  do
    rc = flock(lock_fd, LOCK_EX | LOCK_NB);
  while (rc && errno == EINTR);
  if (rc) {
    why = (errno == EWOULDBLOCK || errno == EAGAIN) ? STORE_BUSY : STORE_FAILED;
    goto out;
  }
  uint64_t current = 0;
  live_fd = open_rel(dirfd, "snapshot.ery", O_RDONLY, 0);
  if (live_fd < 0) {
    if (errno != ENOENT) {
      why = (errno == ELOOP || errno == ENXIO) ? STORE_INVALID : STORE_FAILED;
      goto out;
    }
  } else {
    if (fstat(live_fd, &st))
      goto out;
    if (!S_ISREG(st.st_mode) || st.st_size < 32) {
      why = STORE_INVALID;
      goto out;
    }
    unsigned char hdr[32];
    size_t got = 0;
    while (got < 32) {
      const ssize_t r = read(live_fd, hdr + got, 32 - got);
      if (r < 0 && errno == EINTR)
        continue;
      if (r < 0)
        goto out;
      if (!r) {
        why = STORE_INVALID;
        goto out;
      }
      got += (size_t)r;
    }
    rc = close(live_fd);
    live_fd = -1;
    if (rc)
      goto out;
    if (!header_ok(hdr, (uint64_t)st.st_size, &current)) {
      why = STORE_INVALID;
      goto out;
    }
  }
  if (current != expected) {
    why = STORE_CONFLICT;
    goto out;
  }
  if (unlinkat(dirfd, "snapshot.tmp", 0) && errno != ENOENT)
    goto out;
  tmp_fd = open_rel(dirfd, "snapshot.tmp", O_WRONLY | O_CREAT | O_EXCL, 0600);
  if (tmp_fd < 0)
    goto out;
  made = true;
  size_t done = 0;
  while (done < n) {
    const ssize_t w = write(tmp_fd, from + done, n - done);
    if (w < 0 && errno == EINTR)
      continue;
    if (w <= 0)
      goto out;
    done += (size_t)w;
  }
  if (!settled(tmp_fd))
    goto out;
  rc = close(tmp_fd);
  tmp_fd = -1;
  if (rc)
    goto out;
  if (renameat(dirfd, "snapshot.tmp", dirfd, "snapshot.ery"))
    goto out;
  moved = true;
  if (!settled(dirfd)) {
    why = STORE_UNKNOWN_COMMIT;
    goto out;
  }
  why = STORE_OK;
out:
  if (live_fd >= 0)
    (void)close(live_fd);
  if (tmp_fd >= 0)
    (void)close(tmp_fd);
  if (made && !moved)
    (void)unlinkat(dirfd, "snapshot.tmp", 0);
  if (close(lock_fd) && moved && why == STORE_OK)
    why = STORE_UNKNOWN_COMMIT;
  return (StoreMoved){why, why == STORE_OK ? n : 0};
}
void open_store_env(Store *out, int *dirfd) {
  const char *path = getenv("ERYDAN_STORE_DIR");
  int fd = -1;
  if (path && path[0]) {
    do
      fd = open(path, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
    while (fd < 0 && errno == EINTR);
  }
  *dirfd = fd;
  *out = (Store){.context = dirfd, .read = store_read, .commit = store_commit};
}
void close_store_env(int *dirfd) {
  if (*dirfd >= 0) {
    (void)close(*dirfd);
    *dirfd = -1;
  }
}
