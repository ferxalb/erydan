/* The check of a dynamic library, against the one that the linker of this
   system made: it is taken, and nothing of its code, kind or name can be
   changed. The object and the library are files that the driver made. */
#include "erydan/ery.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define REQUIRE(x)                                                             \
  do {                                                                         \
    if (!(x)) {                                                                \
      fprintf(stderr, "failed line %d: %s\n", __LINE__, #x);                   \
      exit(1);                                                                 \
    }                                                                          \
  } while (0)
enum { MOST = 1 << 21, TEXT = 320 }; /* where an object has its code */
static unsigned char object[MOST], image[MOST];
static size_t load(const char *path, unsigned char *to) {
  FILE *f = fopen(path, "rb");
  REQUIRE(f);
  const size_t n = fread(to, 1, MOST, f);
  REQUIRE(n && n < MOST && !ferror(f) && !fclose(f));
  return n;
}
static uint64_t get(const unsigned char *at, unsigned bytes) {
  uint64_t v = 0;
  for (unsigned k = 0; k < bytes; k++)
    v |= (uint64_t)at[k] << (8 * k);
  return v;
}
static void set(unsigned char *at, uint64_t v, unsigned bytes) {
  for (unsigned k = 0; k < bytes; k++)
    at[k] = (unsigned char)(v >> (8 * k));
}
/* What the library offers is what the object does. The file stays as it is and
   the object says something else, which is an object still: that a function is
   not offered, though its name is there, or that it begins elsewhere. */
static void offered(const Object *o, size_t n, const char *install) {
  enum { SYMTAB = 208, DYSYMTAB = 232 };
  unsigned char *said = malloc(o->size);
  REQUIRE(said);
  const Object other = {said, o->size};
  const uint64_t local = get(object + DYSYMTAB + 12, 4),
                 defined = get(object + DYSYMTAB + 20, 4),
                 symbols = get(object + SYMTAB + 8, 4);
  REQUIRE(defined > 1);
  memcpy(said, object, o->size);
  set(said + DYSYMTAB + 12, local + 1, 4);
  set(said + DYSYMTAB + 16, local + 1, 4);
  set(said + DYSYMTAB + 20, defined - 1, 4);
  set(said + symbols + 16 * local + 4, 0x010e, 4);
  REQUIRE(!matches_library(&other, image, n, install));
  for (uint64_t k = local; k < local + defined; k++) {
    memcpy(said, object, o->size);
    said[symbols + 16 * k + 8] ^= 4;
    REQUIRE(!matches_library(&other, image, n, install));
  }
  memcpy(said, object, o->size);
  REQUIRE(matches_library(&other, image, n, install));
  free(said);
}
/* A file for ARM64 is signed and one for x86-64 is not. The command for that is
   the last one: it goes away, or comes with a part of the file that there is.
 */
static void signed_as(const Object *o, size_t n, const char *install) {
  enum { SIGNATURE = 0x1d, LENGTH = 16 };
  const bool arm64 = get(image + 4, 4) == 0x0100000c;
  const uint64_t count = get(image + 16, 4), length = get(image + 20, 4);
  size_t at = 32, last = 0, data = 0;
  for (uint64_t k = 0; k < count; k++, at += get(image + at + 4, 4)) {
    last = at;
    if (get(image + at, 4) == 0x80000033)
      data = at; /* of the names that it offers */
  }
  unsigned char kept[LENGTH];
  REQUIRE(data && at == 32 + length);
  if (arm64) {
    REQUIRE(get(image + last, 4) == SIGNATURE);
    memcpy(kept, image + last, LENGTH);
    memset(image + last, 0, LENGTH);
  } else {
    memcpy(kept, image + at, LENGTH);
    memcpy(image + at, image + data, LENGTH);
    set(image + at, SIGNATURE, 4);
  }
  set(image + 16, arm64 ? count - 1 : count + 1, 4);
  set(image + 20, arm64 ? length - LENGTH : length + LENGTH, 4);
  REQUIRE(!matches_library(o, image, n, install));
  set(image + 16, count, 4);
  set(image + 20, length, 4);
  memcpy(image + (arm64 ? last : at), kept, LENGTH);
  REQUIRE(matches_library(o, image, n, install));
}
int main(int argc, char **argv) {
  REQUIRE(argc == 4);
  const Object o = {object, load(argv[1], object)};
  const size_t n = load(argv[2], image);
  const char *install = argv[3];
  REQUIRE(matches_library(&o, image, n, install));
  REQUIRE(!matches_library(&o, image, n, "@rpath/other.dylib"));
  REQUIRE(!matches_object(&o, image, n));
  offered(&o, n, install);
  signed_as(&o, n, install);
  /* The code: its size is in the object, and it starts as the object's does,
     before the first call of the system. */
  const size_t size = (size_t)get(object + 64, 8);
  size_t at = 0;
  while (at + size <= n && memcmp(image + at, object + TEXT, 32))
    at++;
  REQUIRE(at + size <= n);
  for (size_t k = 0; k < size; k++) {
    image[at + k] ^= 1;
    REQUIRE(!matches_library(&o, image, n, install));
    image[at + k] ^= 1;
  }
  /* Magic, machine, kind of file and its flags. */
  static const unsigned header[] = {0, 4, 8, 12, 16, 20, 24, 28};
  for (unsigned k = 0; k < sizeof header / sizeof *header; k++) {
    image[header[k]] ^= 1;
    REQUIRE(!matches_library(&o, image, n, install));
    image[header[k]] ^= 1;
  }
  /* A change anywhere else may or may not matter, and is never followed out of
     the file. The copy ends where the file does. */
  for (size_t k = 0; k < n; k += k < 4096 ? 1 : 7) {
    image[k] ^= 0xff;
    (void)matches_library(&o, image, n, install);
    image[k] ^= 0xff;
  }
  for (size_t short_by = 1; short_by < n; short_by += 251) {
    unsigned char *copy = malloc(n - short_by);
    REQUIRE(copy);
    memcpy(copy, image, n - short_by);
    (void)matches_library(&o, copy, n - short_by, install);
    free(copy);
  }
  REQUIRE(matches_library(&o, image, n, install));
  puts("ok");
  return 0;
}
