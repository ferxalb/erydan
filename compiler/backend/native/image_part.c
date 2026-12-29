/* Static ELF64 executable writer backed by tooling/erydan/elf_image.ery.
   `stage` links image.c (the C reference); `ery_self` links this file and the
   compiled elf_image part with no C fallback. witness_direct verifies every
   byte against the object. */
#include "backend/native/native.h"
#include <stdlib.h>
#include <string.h>
#ifdef ERYDAN_NATIVE_PARTS
#include "elf_image_part.h"
#include "part.h"
#define ASK(result, name, ...) ran(ery_##name(__VA_ARGS__, &(result)))
#else
#include "elf_image_part.c"
#define ASK(result, name, ...) (result) = erydan_##name(__VA_ARGS__)
#endif
enum { PAGE = 4096, HEADERS = 176, IMAGE_BATCH = 512 };
bool write_image(const Text *t, unsigned char **out, size_t *size) {
  const uint32_t pages = (t->size + PAGE - 1) / PAGE * PAGE;
  unsigned char *bytes = calloc(1, (size_t)PAGE + pages);
  if (!bytes)
    return false;
  uint64_t written = 0;
  ASK(written, elf_image_header, (uint64_t)t->entry, (uint64_t)pages, bytes,
      HEADERS);
  if (written != HEADERS) {
    free(bytes);
    return false;
  }
  unsigned char *text = bytes + PAGE;
  memcpy(text, t->text, t->size);
  memset(text + t->size, 0xcc, pages - t->size);
  if (t->size <= HEAP_CELLS) {
    uint64_t pairs[2 * IMAGE_BATCH];
    for (uint32_t k = 0; k < t->nlinks;) {
      const uint32_t some =
          t->nlinks - k < IMAGE_BATCH ? t->nlinks - k : IMAGE_BATCH;
      for (uint32_t j = 0; j < some; j++) {
        const Link *l = &t->links[k + j];
        const uint32_t to = l->target < t->nf
                                ? t->start[l->target]
                                : t->routine[UINT32_MAX - l->target];
        pairs[2 * j] = l->at;
        pairs[2 * j + 1] = to;
      }
      uint64_t done = 0;
      ASK(done, elf_image_patch, text, t->size, 0, pairs, 2 * some);
      if (done != some) {
        free(bytes);
        return false;
      }
      k += some;
    }
  } else {
    for (uint32_t k = 0; k < t->nlinks; k++) {
      const Link *l = &t->links[k];
      const uint32_t to = l->target < t->nf
                              ? t->start[l->target]
                              : t->routine[UINT32_MAX - l->target];
      if (l->at > t->size || t->size - l->at < 4) {
        free(bytes);
        return false;
      }
      uint64_t pair[2] = {l->at, to}, done = 0;
      ASK(done, elf_image_patch, text + l->at, 4, l->at, pair, 2);
      if (done != 1) {
        free(bytes);
        return false;
      }
    }
  }
  *out = bytes;
  *size = (size_t)PAGE + pages;
  return true;
}
