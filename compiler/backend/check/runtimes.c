/* What the text of a program ends with: one of the runtimes that were reviewed,
   behind functions that follow one another. It is the same question for every
   form of object, so both readers ask it here. */
#include "backend/check/check.h"
#include "backend/check/digest.h"
#include <string.h>
/* The runtimes that were reviewed, by all their bytes, with the distance of the
   call of main still 0. What each routine does is trusted: the contracts are in
   docs/internals/native.md. An address of a routine is known here only as a
   part of a runtime that is known, so no link can lead into the middle of one.
 */
typedef struct {
  uint32_t size, main;
  Mode mode;
  uint32_t routine[ROUTINES], digest[8];
} Known;
#define STREAMS_ALONE                                                          \
  [ROUTINE_TRAP] = 0x62, [ROUTINE_READ] = 0x11e, [ROUTINE_WRITE] = 0x144,      \
  [ROUTINE_ERROR] = 0x14c
#define STREAMS_AND_MEMORY                                                     \
  [ROUTINE_TRAP] = 0x92, [ROUTINE_ENTER] = 0x17e, [ROUTINE_LEAVE] = 0x197,     \
  [ROUTINE_ALLOC] = 0x1c8, [ROUTINE_NEW] = 0x1e7, [ROUTINE_DROP] = 0x2f3,      \
  [ROUTINE_READ] = 0x3d3, [ROUTINE_WRITE] = 0x3f9, [ROUTINE_ERROR] = 0x401
#define ARGUMENTS                                                              \
  [ROUTINE_TRAP] = 0xa6, [ROUTINE_ENTER] = 0x192, [ROUTINE_LEAVE] = 0x1ab,     \
  [ROUTINE_ALLOC] = 0x1dc, [ROUTINE_NEW] = 0x1fb, [ROUTINE_DROP] = 0x307,      \
  [ROUTINE_READ] = 0x3e7, [ROUTINE_WRITE] = 0x40d, [ROUTINE_ERROR] = 0x415,    \
  [ROUTINE_COUNT] = 0x44e, [ROUTINE_ARGUMENT] = 0x45e
#define SOCKETS_TOO                                                            \
  [ROUTINE_TRAP] = 0xa6, [ROUTINE_ENTER] = 0x192, [ROUTINE_LEAVE] = 0x44e,     \
  [ROUTINE_ALLOC] = 0x1dc, [ROUTINE_NEW] = 0x1fb, [ROUTINE_DROP] = 0x481,      \
  [ROUTINE_READ] = 0x3e7, [ROUTINE_WRITE] = 0x40d, [ROUTINE_ERROR] = 0x415,    \
  [ROUTINE_CLOCK] = 0x4c3, [ROUTINE_LISTEN] = 0x63b,                           \
  [ROUTINE_CONNECT] = 0x6fb, [ROUTINE_WAIT] = 0x8c4,                           \
  [ROUTINE_READABLE] = 0x82d, [ROUTINE_WRITABLE] = 0x831,                      \
  [ROUTINE_ACCEPT] = 0x7a0, [ROUTINE_RECEIVE] = 0x7ec, [ROUTINE_SEND] = 0x7f1, \
  [ROUTINE_CLOSE] = 0x5e2
static const Known known_runtime[] = {
    /* Version 1, for programs that do not allocate. */
    {223,
     7,
     MODE_RESULT,
     {[ROUTINE_TRAP] = 0x23},
     {0x15969cb5, 0x9b927da5, 0xa1c918e3, 0x024e8db7, 0xdbb26b8b, 0x3e013da8,
      0xe931e593, 0xa7f0877a}},
    /* Version 2, with the memory of regions and owners. */
    {916,
     30,
     MODE_RESULT,
     {[ROUTINE_TRAP] = 0x53,
      [ROUTINE_ENTER] = 0x13f,
      [ROUTINE_LEAVE] = 0x158,
      [ROUTINE_ALLOC] = 0x189,
      [ROUTINE_NEW] = 0x1a8,
      [ROUTINE_DROP] = 0x2b4},
     {0xe9a9336b, 0x4badbb00, 0x0bb10277, 0x782ae041, 0xfb792caa, 0xaa58fec1,
      0x45874fd1, 0x0c4e7bf6}},
    /* Version 3, version 1 with the standard streams, as each mode has it. */
    {389,
     42,
     MODE_RESULT,
     {STREAMS_ALONE},
     {0x1d0a7a11, 0x60789265, 0xcf8dc909, 0x1b71b0fd, 0x75881ade, 0xcae90491,
      0xb96d9c19, 0x3a216706}},
    {389,
     42,
     MODE_APPLICATION,
     {STREAMS_ALONE},
     {0xc70f90d7, 0x0d9e36d4, 0xb50ab5bd, 0x72bf0ef7, 0xc5df69c0, 0x16bf3820,
      0x08389893, 0xc8d594d6}},
    /* Version 4, version 2 with them. */
    {1082,
     65,
     MODE_RESULT,
     {STREAMS_AND_MEMORY},
     {0xdc10eab4, 0xd1941856, 0x3de661f5, 0xda6c1a1a, 0xe646d1d0, 0xe908a597,
      0xc438fcf0, 0xf97c09b0}},
    {1082,
     65,
     MODE_APPLICATION,
     {STREAMS_AND_MEMORY},
     {0x0675912d, 0xff1ea395, 0x52f4063b, 0x885b15d8, 0xedf3f4fd, 0x016146fb,
      0xf046c690, 0xe933691b}},
    /* Version 5, version 4 behind another entry and with the arguments. */
    {1215,
     85,
     MODE_RESULT,
     {ARGUMENTS},
     {0x6c133696, 0x7d7b5a3f, 0x8ab2ce5d, 0xef0388be, 0x7ecba35b, 0x46cfac5b,
      0x1dbbe511, 0x7dc35a5f}},
    {1215,
     85,
     MODE_APPLICATION,
     {ARGUMENTS},
     {0xc826fce6, 0x541e5df6, 0x14e53560, 0xd2f92b45, 0xc23847cb, 0xcba7fdaa,
      0x59a83784, 0xda5a9f4b}},
    /* Version 6, version 5 with files. */
    {1603,
     85,
     MODE_RESULT,
     {ARGUMENTS, [ROUTINE_READ_FILE] = 0x4bf, [ROUTINE_CREATE_FILE] = 0x4c7},
     {0x46b10d7f, 0xd1e862b4, 0x72ffd29b, 0x3791bb4f, 0xc8de115a, 0x8ae9a3a2,
      0x2ad03b8a, 0xadb5beff}},
    {1603,
     85,
     MODE_APPLICATION,
     {ARGUMENTS, [ROUTINE_READ_FILE] = 0x4bf, [ROUTINE_CREATE_FILE] = 0x4c7},
     {0x86c67a5e, 0x41af4ca4, 0x9bce1d8e, 0xd376ef86, 0xad1e9634, 0xe976cdb0,
      0xfa1fbd1a, 0x99c97779}},
    /* Version 7, version 5 with sockets and the clock, and a longer state. */
    {2588,
     85,
     MODE_RESULT,
     {SOCKETS_TOO, [ROUTINE_COUNT] = 0x9ab, [ROUTINE_ARGUMENT] = 0x9bb},
     {0xcb9c06a8, 0xd8dba6ce, 0x3e65df0a, 0x4a6ab9ca, 0x16d8ff9e, 0xc0c95359,
      0x5c92913f, 0x87fc4a8d}},
    {2588,
     85,
     MODE_APPLICATION,
     {SOCKETS_TOO, [ROUTINE_COUNT] = 0x9ab, [ROUTINE_ARGUMENT] = 0x9bb},
     {0xb12caa50, 0x8831dba1, 0xd78c90fe, 0x312d7d15, 0x9c036aa9, 0x41e32f92,
      0xf516de81, 0x2c24d6ef}},
    /* Version 8, version 6 with them. */
    {2976,
     85,
     MODE_RESULT,
     {SOCKETS_TOO, [ROUTINE_COUNT] = 0x9ab, [ROUTINE_ARGUMENT] = 0x9bb,
      [ROUTINE_READ_FILE] = 0xa1c, [ROUTINE_CREATE_FILE] = 0xa24},
     {0x3b971902, 0x31b71502, 0x85f9a4a3, 0x270d54b7, 0x17ce911c, 0x2bb6da25,
      0x2c71c84e, 0x81a3f297}},
    {2976,
     85,
     MODE_APPLICATION,
     {SOCKETS_TOO, [ROUTINE_COUNT] = 0x9ab, [ROUTINE_ARGUMENT] = 0x9bb,
      [ROUTINE_READ_FILE] = 0xa1c, [ROUTINE_CREATE_FILE] = 0xa24},
     {0xd07ec9ae, 0x333518aa, 0xea597a95, 0x6ef8eb29, 0xa0de51af, 0x6cad04e0,
      0xc93d66ce, 0xddd7924d}},
    /* Version 9, the memory of version 2 for the calls of a library. */
    {877,
     0,
     MODE_RESULT,
     {[ROUTINE_TRAP] = 0x10,
      [ROUTINE_ENTER] = 0xfc,
      [ROUTINE_LEAVE] = 0x115,
      [ROUTINE_ALLOC] = 0x146,
      [ROUTINE_NEW] = 0x165,
      [ROUTINE_DROP] = 0x271,
      [ROUTINE_RETURN] = 0x351},
     {0xeee2ae1a, 0x112e1827, 0x22aa8bd0, 0x569fe15c, 0xaa9302d4, 0x72489d25,
      0xb5beddd6, 0x57eb2056}}};
#undef SOCKETS_TOO
#undef STREAMS_ALONE
#undef STREAMS_AND_MEMORY
#undef ARGUMENTS
/* What the operations of a program reach. A runtime that has more would make
   the object say more than the program does. */
static bool permitted(const IR *p, const Known *runtime) {
  bool arguments = false, files = false, network = false;
  for (unsigned j = 0; p && j < p->count; j++) {
    arguments |= is_access(p->ins[j].op) || is_net(p->ins[j].op);
    network |= is_net(p->ins[j].op);
    files |= p->ins[j].op == READ_FILE || p->ins[j].op == CREATE_FILE;
  }
  return !runtime->routine[ROUTINE_COUNT] == !arguments &&
         !runtime->routine[ROUTINE_READ_FILE] == !files &&
         !runtime->routine[ROUTINE_LISTEN] == !network;
}
static const Known *recognized(const Text *t) {
  uint32_t is[8];
  digest(t->text + t->entry, t->size - t->entry, is);
  for (unsigned k = 0; k < sizeof known_runtime / sizeof *known_runtime; k++)
    if (t->size - t->entry == known_runtime[k].size &&
        !memcmp(is, known_runtime[k].digest, sizeof is))
      return &known_runtime[k];
  return NULL;
}
/* The same runtimes for macOS: the bytes that enter the kernel are calls of
   adapters behind them, and one that starts a process has 2 more bytes at its
   start, or 9 with sockets, as the state of their queue is made there. Each
   call of the system is a part of the digest, as 4 bytes for where it is and 1
   for the function, behind all bytes of the runtime. So none can go to another
   function than the one that was reviewed. */
enum {
  SHIFTED = 2,
  WITH_QUEUE = 9,
  CALL_BYTES = 5,
  CALLS = 64,
  LONGEST = 8192
};
static const struct {
  unsigned char like; /* its place in the table above */
  uint32_t size, digest[8];
} known_darwin[] = {{0,
                     384,
                     {0xf7646281, 0x16cabfa7, 0x64411f28, 0xae51658e,
                      0xde507baf, 0xbad89090, 0x7643ac45, 0x08aea01b}},
                    {1,
                     1493,
                     {0x7a6700b5, 0x420ed0ce, 0x80969061, 0x4df6f05e,
                      0x81b83500, 0x4d332bd2, 0xc29b8221, 0xb456b578}},
                    {2,
                     647,
                     {0x35d6d4fd, 0xaa2e9ba6, 0x300e4947, 0xe5bbf119,
                      0x6ffe318a, 0x1bb37299, 0xb7500fe7, 0x20e87df9}},
                    {3,
                     647,
                     {0x3d5c761c, 0x9a8a472f, 0x95073c18, 0xaa8a3bc3,
                      0x8b352636, 0xf75afa8a, 0x6c3ad972, 0x34bc9237}},
                    {4,
                     1756,
                     {0x08116243, 0x0c32fd3b, 0xc84a1fa6, 0x07386883,
                      0xe67c5c7c, 0x50fc45f9, 0x9ce49118, 0x74d7b75c}},
                    {5,
                     1756,
                     {0x927e5843, 0xfafddfeb, 0x8baddb0d, 0xcbe30805,
                      0x9ae248d2, 0xedfaf12b, 0xc12248f6, 0x11daf996}},
                    {6,
                     1899,
                     {0xad6b811c, 0x877882fd, 0xc0f05db4, 0xbf528cdc,
                      0x49107de9, 0x050e3194, 0xb73e074e, 0xe8423519}},
                    {7,
                     1899,
                     {0x9c9b43e7, 0x76148838, 0x384dc4ed, 0xdf450e5b,
                      0x528c29ed, 0x2ac6b04a, 0xfa5c6506, 0x921326f1}},
                    {8,
                     2434,
                     {0x95be92c9, 0x360407ae, 0x2eca182a, 0x41f14b9e,
                      0xd4b99d6c, 0xf7095ea8, 0x32c8d807, 0xc84101d4}},
                    {9,
                     2434,
                     {0x13abe6f8, 0x2e3ee199, 0xf7b1ee22, 0x32bf0a83,
                      0xd222c3cb, 0x9054a605, 0xa6778b6e, 0xf64f7124}},
                    {10,
                     4612,
                     {0x44c15c44, 0x66cb5989, 0x27ba57ef, 0x0e560ffc,
                      0x802aaddb, 0xfb98adb3, 0x7f3b9010, 0xbc790b0b}},
                    {11,
                     4612,
                     {0x5c37ff46, 0xc562ed57, 0x27d8bb3c, 0xe95172f7,
                      0xe5a0dc9d, 0x54865858, 0xf48779bf, 0x3fa1f8b0}},
                    {12,
                     5115,
                     {0x8f109901, 0xdae09a65, 0x03d12a3d, 0xa068b2c2,
                      0xc10931c4, 0x08141dc6, 0x084d37f4, 0x41d3dd29}},
                    {13,
                     5115,
                     {0x38cf6f3d, 0xfe2bf74b, 0x9ada4ebe, 0x8cb9a4a0,
                      0x960751a1, 0x0fa7aa52, 0x74cce713, 0x22f026a9}},
                    {14,
                     1308,
                     {0xeac5ce62, 0x1bc87b0a, 0xecee8846, 0x260cd65f,
                      0x24b358a6, 0x8761709b, 0x959bc078, 0xd5f7c2ad}}};
/* The digest of a runtime for macOS, with its calls of the system. */
static bool with_calls(const Text *t, uint32_t is[8]) {
  unsigned char all[LONGEST + CALLS * CALL_BYTES];
  const uint32_t size = t->size - t->entry;
  uint32_t n = size, calls = 0;
  if (size > LONGEST)
    return false;
  memcpy(all, t->text + t->entry, size);
  for (uint32_t k = 0; k < t->nlinks; k++) {
    const uint32_t at = t->links[k].at,
                   external = LINK_EXTERNAL(0) - t->links[k].target;
    if (external >= EXTERNALS || is_external_netx(external))
      continue;
    if (at < t->entry || size < 4 || at - t->entry > size - 4 ||
        calls++ == CALLS)
      return false;
    for (unsigned b = 0; b < 4; b++)
      all[n++] = (unsigned char)((at - t->entry) >> (8 * b));
    all[n++] = (unsigned char)external;
  }
  digest(all, n, is);
  return true;
}
/* Those for ARM64, with the distance of every call still 0 and their calls of
   the system in the digest, as above. */
#define ARM64_MEMORY(at)                                                       \
  [ROUTINE_TRAP] = (at) + 0x80, [ROUTINE_ENTER] = (at) + 0x190,                \
  [ROUTINE_LEAVE] = (at) + 0x1b4, [ROUTINE_ALLOC] = (at) + 0x20c,              \
  [ROUTINE_NEW] = (at) + 0x234
#define ARM64_STREAMS(at)                                                      \
  [ROUTINE_READ] = (at) + 0x24, [ROUTINE_WRITE] = (at) + 0x2c,                 \
  [ROUTINE_ERROR] = (at) + 0x34
#define ARM64_ARGUMENTS(at)                                                    \
  ARM64_MEMORY(at), ARM64_STREAMS((at) + 0x644),                               \
      [ROUTINE_COUNT] = (at) + 0x704, [ROUTINE_ARGUMENT] = (at) + 0x72c
#define ARM64_FILES(at)                                                        \
  [ROUTINE_READ_FILE] = (at) + 0x44, [ROUTINE_CREATE_FILE] = (at) + 0x23c
#define ARM64_SOCKETS(at)                                                      \
  [ROUTINE_CLOCK] = (at), [ROUTINE_LISTEN] = (at) + 0x50,                      \
  [ROUTINE_CONNECT] = (at) + 0x3b4, [ROUTINE_WAIT] = (at) + 0x5d4,             \
  [ROUTINE_READABLE] = (at) + 0x7f4, [ROUTINE_WRITABLE] = (at) + 0x8e8,        \
  [ROUTINE_ACCEPT] = (at) + 0x918, [ROUTINE_RECEIVE] = (at) + 0xb50,           \
  [ROUTINE_SEND] = (at) + 0xc48, [ROUTINE_CLOSE] = (at) + 0xc78,               \
  [ROUTINE_DROP] = (at) + 0xd54
/* One with arguments has 4 bytes before the others, or 20 with sockets. */
static const Known known_arm64[] = {
    /* Without memory, and with it. */
    {284,
     0xc,
     MODE_RESULT,
     {[ROUTINE_TRAP] = 0x48},
     {0x7d473e26, 0xd2882d26, 0xe7d954eb, 0xaf5d3ad3, 0x245a7ddd, 0xab642fd3,
      0x4ac0b3d2, 0xeb02eda4}},
    {0x644,
     0x28,
     MODE_RESULT,
     {ARM64_MEMORY(0), [ROUTINE_DROP] = 0x370},
     {0x14685441, 0x92f39a65, 0x8a5cee61, 0x6c523893, 0x8a02f129, 0x5faa4f4f,
      0x796c32a6, 0x637b06c8}},
    /* With the streams, in the same order. */
    {476,
     0xc,
     MODE_RESULT,
     {[ROUTINE_TRAP] = 0x48, ARM64_STREAMS(0x11c)},
     {0xa3d23d07, 0x1e8686a0, 0x7d1cbdb9, 0x424e39ff, 0xebd5826a, 0xbfd20fab,
      0xd12d87a3, 0xedaa96eb}},
    {476,
     0xc,
     MODE_APPLICATION,
     {[ROUTINE_TRAP] = 0x48, ARM64_STREAMS(0x11c)},
     {0x794c0659, 0xb5cb0bd7, 0x3a2748bf, 0xa600a6db, 0xeae96cbd, 0x8a65e506,
      0x0e06c0c2, 0x8da42195}},
    {0x704,
     0x28,
     MODE_RESULT,
     {ARM64_MEMORY(0), [ROUTINE_DROP] = 0x370, ARM64_STREAMS(0x644)},
     {0x03aa3fb8, 0xfc8292bc, 0xaf2ebfa9, 0x88ad434e, 0x34477882, 0xdf0f7de2,
      0xde2d1425, 0x9dfe27a5}},
    {0x704,
     0x28,
     MODE_APPLICATION,
     {ARM64_MEMORY(0), [ROUTINE_DROP] = 0x370, ARM64_STREAMS(0x644)},
     {0x509780e6, 0x335a9071, 0xdc4e4dd0, 0x4c928e9f, 0xcc163b07, 0x9b4830e3,
      0x8e2f1794, 0x1a481483}},
    /* With arguments, and then with files too. */
    {0x7d0,
     0x2c,
     MODE_RESULT,
     {ARM64_ARGUMENTS(4), [ROUTINE_DROP] = 0x374},
     {0xd4fcea87, 0xa39f7891, 0x7298534f, 0x406f46a5, 0x88401674, 0x4223fe6b,
      0x26345bfd, 0x906aece0}},
    {0x7d0,
     0x2c,
     MODE_APPLICATION,
     {ARM64_ARGUMENTS(4), [ROUTINE_DROP] = 0x374},
     {0x18146921, 0x54d3dbe3, 0x0ac17ba6, 0xa4b39f42, 0xc780fd3b, 0x72298ace,
      0xd5441a9b, 0x1df2748d}},
    {0xbb8,
     0x2c,
     MODE_RESULT,
     {ARM64_ARGUMENTS(4), [ROUTINE_DROP] = 0x374, ARM64_FILES(0x7d0)},
     {0x9a5c4552, 0xb271fe10, 0x55911617, 0xa6936758, 0x9327e4d9, 0x84365ab6,
      0x7b1fa52a, 0x7aa1098c}},
    {0xbb8,
     0x2c,
     MODE_APPLICATION,
     {ARM64_ARGUMENTS(4), [ROUTINE_DROP] = 0x374, ARM64_FILES(0x7d0)},
     {0x0039fa68, 0x864a8431, 0xc971b839, 0x833ca2dc, 0x4a956c40, 0xc18a7824,
      0xf238bbb8, 0xb5196866}},
    /* With arguments and sockets, and then with files too. */
    {0x15b8,
     0x3c,
     MODE_RESULT,
     {ARM64_ARGUMENTS(0x14), ARM64_SOCKETS(0x7e0)},
     {0x1aac3081, 0xf0a9d283, 0xfd5ebe13, 0x67cdce74, 0x7aca5d30, 0x02ed2130,
      0x4356f1ee, 0x5e9c633a}},
    {0x15b8,
     0x3c,
     MODE_APPLICATION,
     {ARM64_ARGUMENTS(0x14), ARM64_SOCKETS(0x7e0)},
     {0xdb369d8f, 0xfb44e751, 0x448fd03a, 0xde9e0dc1, 0xad1c8cfd, 0x4fd4c6e3,
      0xcc0d12db, 0x7b6066bb}},
    {0x19a0,
     0x3c,
     MODE_RESULT,
     {ARM64_ARGUMENTS(0x14), ARM64_FILES(0x7e0), ARM64_SOCKETS(0xbc8)},
     {0x3fcf66c8, 0x802e8fb6, 0x63364d6c, 0x06423719, 0x0a87cf10, 0xe8d2db2e,
      0x237acdbd, 0xbd961162}},
    {0x19a0,
     0x3c,
     MODE_APPLICATION,
     {ARM64_ARGUMENTS(0x14), ARM64_FILES(0x7e0), ARM64_SOCKETS(0xbc8)},
     {0x3c6afa87, 0x56eb2e93, 0x513d00ca, 0xd0cd3b3c, 0x40e53cdd, 0x581ade19,
      0xd5414b3a, 0x04dc2601}},
    /* For the calls of a library. */
    {0x674,
     0,
     MODE_RESULT,
     {ARM64_MEMORY(0), [ROUTINE_DROP] = 0x370, [ROUTINE_RETURN] = 4},
     {0xa4e1e124, 0x6f672a2c, 0x8eae9006, 0xf24a6777, 0x9ea21156, 0xb8a8745f,
      0x67d8afd7, 0xdecf20ee}}};
#undef ARM64_MEMORY
#undef ARM64_STREAMS
#undef ARM64_ARGUMENTS
#undef ARM64_FILES
#undef ARM64_SOCKETS
static bool recognized_arm64(const Text *t, Known *found) {
  uint32_t is[8];
  if (!with_calls(t, is))
    return false;
  for (unsigned k = 0; k < sizeof known_arm64 / sizeof *known_arm64; k++)
    if (t->size - t->entry == known_arm64[k].size &&
        !memcmp(is, known_arm64[k].digest, sizeof is)) {
      *found = known_arm64[k];
      return true;
    }
  return false;
}
static bool recognized_darwin(const Text *t, Known *found) {
  const uint32_t size = t->size - t->entry;
  uint32_t is[8];
  if (!with_calls(t, is))
    return false;
  for (unsigned k = 0; k < sizeof known_darwin / sizeof *known_darwin; k++)
    if (size == known_darwin[k].size &&
        !memcmp(is, known_darwin[k].digest, sizeof is)) {
      *found = known_runtime[known_darwin[k].like];
      if (found->routine[ROUTINE_RETURN])
        return true;
      const uint32_t shift =
          found->routine[ROUTINE_LISTEN] ? WITH_QUEUE : SHIFTED;
      found->main += shift;
      for (unsigned j = 0; j < ROUTINES; j++)
        found->routine[j] += found->routine[j] ? shift : 0;
      return true;
    }
  return false;
}
bool witness_runtime(const Text *t, uint32_t routine[ROUTINES]) {
  const bool library = t->nexported, arm64 = t->isa == ISA_AARCH64;
  if (t->entry > t->size)
    return false;
  /* Functions follow one another with only int3 between them, or what is
     undefined on ARM64, then the entries
     of a library do, and the runtime follows them. */
  const uint32_t pieces = t->nf + t->nexported;
  uint32_t past = 0;
  for (uint32_t k = 0; k <= pieces; k++) {
    uint32_t next = k < pieces ? t->start[k] : t->entry;
    if (next < past || next - past >= 16 || next % 16 || next > t->size)
      return false;
    for (; past < next; past++)
      if (t->text[past] != (arm64 ? 0 : 0xcc))
        return false;
    if (k < pieces)
      past = t->end[k];
  }
  Known here;
  const Known *runtime = &here;
  if (t->system == OS_LINUX && !arm64)
    runtime = recognized(t);
  else if (t->system != OS_MACOS ||
           !(arm64 ? recognized_arm64 : recognized_darwin)(t, &here))
    return false;
  /* One that ends the process in the other way is not what was asked for. */
  if (!runtime || runtime->mode != t->mode ||
      !runtime->routine[ROUTINE_RETURN] == library || !permitted(t->p, runtime))
    return false;
  /* The runtime calls main and nothing else of the program, and that of a
     library nothing. Only a runtime calls the system. */
  uint32_t mains = 0;
  for (uint32_t k = 0; k < t->nlinks; k++) {
    const Link *l = &t->links[k];
    if (LINK_EXTERNAL(0) - l->target < EXTERNALS) {
      const uint32_t ext = LINK_EXTERNAL(0) - l->target;
      /* Only functions call the runtime of std::netx. On Linux nothing else is
         outside: a runtime there asks the kernel itself. */
      if (is_external_netx(ext) ? l->at >= t->entry
                                : t->system != OS_MACOS || l->at < t->entry)
        return false;
    } else if (l->at >= t->entry) {
      if (library || l->target != t->main_id ||
          l->at != t->entry + runtime->main)
        return false;
      mains++;
    }
  }
  for (unsigned k = 0; k < ROUTINES; k++)
    routine[k] = runtime->routine[k] ? t->entry + runtime->routine[k] : 0;
  return mains == !library;
}
bool witness_target(const Text *t, const uint32_t routine[ROUTINES],
                    uint32_t target, uint32_t *to) {
  const uint32_t which = LINK_TRAP - target;
  if (target < t->nf)
    *to = t->start[target];
  else if (which < ROUTINES && routine[which])
    *to = routine[which];
  else
    return false;
  return true;
}
