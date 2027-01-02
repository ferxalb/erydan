#ifndef STORE_DISK_H
#define STORE_DISK_H
/* The directory of a store and what a system does with it, for tests alone: the
   three files that ADR 038 names, in memory, and calls that can each be made to
   fail. It knows nothing of a processor or of the numbers of a system, which
   store_followed.c has. Every call is kept as a letter, so that a test can say
   which there must be and in what order:
     l o n  opens the lock, the live snapshot, a new temporary file
     t r w  asks what a file is, reads it, writes it
     k      takes the lock          F S  flushes, by the drive or by fsync
     u m    removes the temporary file, puts it in the place of the live one
     c      closes a file                                                     */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef enum {
  NO_ERROR,
  NO_FILE,
  INTERRUPTED_CALL,
  DISK_ERROR,
  WOULD_WAIT,
  A_LINK,
  NO_DEVICE,
  NO_SUCH_CALL, /* of a file system without a flush, in three ways */
  NO_TERMINAL,
  NO_ARGUMENT,
  DENIED,
  DISK_ERRORS
} DiskError;
enum { LOCK_FILE, LIVE_FILE, TMP_FILE, DISK_FILES };
enum { DIRECTORY_FD = 20, FIRST_FD = 30, FILE_ROOM = 128, CALLS_KEPT = 64 };
typedef struct {
  bool there, regular;
  DiskError closed; /* what opening it says */
  unsigned char bytes[FILE_ROOM];
  size_t n;
} DiskFile;
typedef struct {
  DiskFile file[DISK_FILES];
  bool held;      /* another process has the lock */
  size_t piece;   /* the most that one call moves, or 0 for all */
  unsigned fails; /* the call that fails, from 1, or 0 */
  DiskError how;
  unsigned lost;  /* the opens of the lock that still find no file */
  /* What has happened. */
  char calls[CALLS_KEPT];
  unsigned count;
  bool open[DISK_FILES], mine;
  size_t at[DISK_FILES];
  const char *wrong; /* a call that no store makes */
} Disk;
/* How a file is opened. */
typedef struct {
  bool writes, creates, exclusive;
  unsigned mode;
} DiskOpen;
/* Each says 0 or more, or a DiskError below 0. */
long disk_open(Disk *, int directory, const char *name, DiskOpen how);
long disk_look(Disk *, long fd, bool *regular, uint64_t *size);
long disk_read(Disk *, long fd, unsigned char *to, size_t n);
long disk_write(Disk *, long fd, const unsigned char *from, size_t n);
long disk_lock(Disk *, long fd);
long disk_settle(Disk *, long fd, bool by_the_drive);
long disk_remove(Disk *, int directory, const char *name);
long disk_rename(Disk *, int from, const char *name, int to, const char *as);
long disk_close(Disk *, long fd);
/* store_followed.c. The runtimes for Linux on x86-64 and macOS on ARM64, each
   followed on every host against that directory. NULL or what was wrong. */
const char *stores_followed(void);
#endif
