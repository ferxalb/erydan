/* Stands between a program and the two calls of macOS that bring a file to its
   disk, for std_store (ADR 038). STORE_SYNC_LOG names a file that gets `F` for
   each F_FULLFSYNC and `s` for each fsync. STORE_SYNC_ERROR is the error that
   every F_FULLFSYNC then has. STORE_LOCK_OPEN_ERROR fails the lock open by
   that error, as often as STORE_LOCK_OPEN_TIMES says or else every time. All
   other calls go on unchanged. */
#define _DARWIN_C_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
static void note(char what) {
  const char *path = getenv("STORE_SYNC_LOG");
  const int log = path ? open(path, O_WRONLY | O_CREAT | O_APPEND, 0600) : -1;
  if (log < 0 || write(log, &what, 1) != 1)
    abort();
  close(log);
}
static int own_fcntl(int fd, int what, ...) {
  va_list more;
  va_start(more, what);
  void *with = va_arg(more, void *);
  va_end(more);
  if (what != F_FULLFSYNC)
    return fcntl(fd, what, with);
  note('F');
  const char *error = getenv("STORE_SYNC_ERROR");
  if (!error)
    return fcntl(fd, what);
  errno = atoi(error);
  return -1;
}
static int own_fsync(int fd) {
  note('s');
  return fsync(fd);
}
static int own_openat(int fd, const char *name, int flags, ...) {
  const char *error = getenv("STORE_LOCK_OPEN_ERROR");
  const char *times = getenv("STORE_LOCK_OPEN_TIMES");
  static int failed;
  if (error && !strcmp(name, "snapshot.lock") &&
      (!times || failed++ < atoi(times))) {
    errno = atoi(error);
    return -1;
  }
  if (!(flags & O_CREAT))
    return openat(fd, name, flags);
  va_list more;
  va_start(more, flags);
  const int mode = va_arg(more, int);
  va_end(more);
  return openat(fd, name, flags, mode);
}
__attribute__((used, section("__DATA,__interpose"))) static const struct {
  const void *own, *theirs;
} instead[] = {{(const void *)own_fcntl, (const void *)fcntl},
               {(const void *)own_fsync, (const void *)fsync},
               {(const void *)own_openat, (const void *)openat}};
