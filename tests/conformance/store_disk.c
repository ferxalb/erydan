/* The directory of a store in memory. */
#include "store_disk.h"
#include <string.h>
static const char *const file_name[DISK_FILES] = {
    "snapshot.lock", "snapshot.ery", "snapshot.tmp"};
static long wrong(Disk *d, const char *why) {
  if (!d->wrong)
    d->wrong = why;
  return -DISK_ERROR;
}
/* Keeps a call, and says how it fails or 0. */
static long called(Disk *d, char letter) {
  if (d->count + 1 >= CALLS_KEPT)
    return wrong(d, "too many calls");
  d->calls[d->count++] = letter;
  d->calls[d->count] = 0;
  return d->count == d->fails ? -(long)d->how : 0;
}
/* The file of a descriptor, which has to be open, or -1. */
static int file_of(Disk *d, long fd) {
  const long k = fd - FIRST_FD;
  if (k >= 0 && k < DISK_FILES && d->open[k])
    return (int)k;
  wrong(d, "a call for what is not open");
  return -1;
}
long disk_open(Disk *d, int directory, const char *name, DiskOpen how) {
  static const char letter[] = {'l', 'o', 'n'};
  int k = 0;
  while (k < DISK_FILES && strcmp(name, file_name[k]))
    k++;
  if (directory != DIRECTORY_FD || k == DISK_FILES)
    return wrong(d, "another file is opened");
  if (d->open[k])
    return wrong(d, "a file is opened twice");
  if (how.writes != (k != LIVE_FILE) || how.creates != (k != LIVE_FILE) ||
      how.exclusive != (k == TMP_FILE) || (how.creates && how.mode != 0600))
    return wrong(d, "a file is opened in another way");
  const long no = called(d, letter[k]);
  if (no)
    return no;
  DiskFile *f = &d->file[k];
  if (k == LOCK_FILE && d->lost) {
    d->lost--;
    return -NO_FILE;
  }
  if (f->closed)
    return -(long)f->closed;
  if (!f->there && !how.creates)
    return -NO_FILE;
  if (f->there && how.exclusive)
    return -DISK_ERROR;
  if (!f->there)
    *f = (DiskFile){.there = true, .regular = true};
  d->open[k] = true;
  d->at[k] = 0;
  return FIRST_FD + k;
}
long disk_look(Disk *d, long fd, bool *regular, uint64_t *size) {
  const int k = file_of(d, fd);
  const long no = k < 0 ? -DISK_ERROR : called(d, 't');
  if (no)
    return no;
  *regular = d->file[k].regular;
  *size = d->file[k].n;
  return 0;
}
static size_t piece(const Disk *d, size_t n) {
  return d->piece && n > d->piece ? d->piece : n;
}
long disk_read(Disk *d, long fd, unsigned char *to, size_t n) {
  const int k = file_of(d, fd);
  const long no = k < 0 ? -DISK_ERROR : called(d, 'r');
  if (no)
    return no;
  if (k != LIVE_FILE || !n || !to)
    return wrong(d, "a read of another kind");
  const size_t left = d->file[k].n - d->at[k],
               got = piece(d, n < left ? n : left);
  memcpy(to, d->file[k].bytes + d->at[k], got);
  d->at[k] += got;
  return (long)got;
}
long disk_write(Disk *d, long fd, const unsigned char *from, size_t n) {
  const int k = file_of(d, fd);
  const long no = k < 0 ? -DISK_ERROR : called(d, 'w');
  if (no)
    return no;
  const size_t put = piece(d, n);
  if (k != TMP_FILE || !n || !from || put > FILE_ROOM - d->file[k].n)
    return wrong(d, "a write of another kind");
  memcpy(d->file[k].bytes + d->file[k].n, from, put);
  d->file[k].n += put;
  return (long)put;
}
long disk_lock(Disk *d, long fd) {
  const int k = file_of(d, fd);
  const long no = k < 0 ? -DISK_ERROR : called(d, 'k');
  if (no)
    return no;
  if (k != LOCK_FILE || d->mine)
    return wrong(d, "another lock");
  if (d->held)
    return -WOULD_WAIT;
  d->mine = true;
  return 0;
}
long disk_settle(Disk *d, long fd, bool by_the_drive) {
  if (fd != DIRECTORY_FD && file_of(d, fd) != TMP_FILE)
    return wrong(d, "another file is flushed");
  return called(d, by_the_drive ? 'F' : 'S');
}
long disk_remove(Disk *d, int directory, const char *name) {
  if (directory != DIRECTORY_FD || strcmp(name, file_name[TMP_FILE]))
    return wrong(d, "another file is removed");
  if (!d->mine)
    return wrong(d, "a file is removed without the lock");
  const long no = called(d, 'u');
  if (no)
    return no;
  if (!d->file[TMP_FILE].there)
    return -NO_FILE;
  d->file[TMP_FILE] = (DiskFile){0};
  return 0;
}
long disk_rename(Disk *d, int from, const char *name, int to, const char *as) {
  if (from != DIRECTORY_FD || to != DIRECTORY_FD ||
      strcmp(name, file_name[TMP_FILE]) || strcmp(as, file_name[LIVE_FILE]))
    return wrong(d, "another name");
  if (!d->mine || d->open[TMP_FILE] || !d->file[TMP_FILE].there)
    return wrong(d, "a file takes its place too early");
  const long no = called(d, 'm');
  if (no)
    return no;
  d->file[LIVE_FILE] = d->file[TMP_FILE];
  d->file[TMP_FILE] = (DiskFile){0};
  return 0;
}
long disk_close(Disk *d, long fd) {
  const int k = file_of(d, fd);
  if (k < 0)
    return -DISK_ERROR;
  d->open[k] = false; /* whatever it says */
  if (k == LOCK_FILE)
    d->mine = false;
  return called(d, 'c');
}
