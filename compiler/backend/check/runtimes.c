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
  bool arguments = false, files = false, network = false, store = false;
  for (unsigned j = 0; p && j < p->count; j++) {
    arguments |= is_access(p->ins[j].op) || is_net(p->ins[j].op) ||
                 is_store(p->ins[j].op);
    network |= is_net(p->ins[j].op);
    files |= p->ins[j].op == READ_FILE || p->ins[j].op == CREATE_FILE;
    store |= is_store(p->ins[j].op);
    arguments |= p->ins[j].op == SETTING; /* which lie below the environment */
  }
  return !runtime->routine[ROUTINE_COUNT] == !arguments &&
         !runtime->routine[ROUTINE_READ_FILE] == !files &&
         !runtime->routine[ROUTINE_LISTEN] == !network &&
         !runtime->routine[ROUTINE_STORE_READ] == !store;
}
/* One of the above with std::store behind it (ADR 038), and its digest. */
typedef struct {
  unsigned char like; /* its place in the table without */
  uint32_t digest[8];
} Stored;
/* For Linux. The call of what opens the directory is before all but the entry,
   and its routines are at the end. */
enum {
  LINUX_STORE = 0x654,
  LINUX_STORE_CALL = 5,
  LINUX_STORE_READ = 0xad,
  LINUX_STORE_COMMIT = 0x254
};
static const Stored known_store_linux[] = {
    {6,
     {0x850e7f29, 0x0459080d, 0x6afed920, 0x144e75e1, 0x427bdc5f, 0xa367127c,
      0x004ac446, 0x56536fd3}},
    {7,
     {0x6f467905, 0x281d8dc1, 0xcb49cea6, 0x98cd2e8b, 0x23403a1f, 0xce112cc2,
      0xe5a8723e, 0x6c90edd2}},
    {8,
     {0xb53d0029, 0x574c40d1, 0x40b0fb1c, 0xc1b48d81, 0x0f981750, 0xc7638306,
      0x1b57a4e1, 0xd2b2e0ca}},
    {9,
     {0x11211b0d, 0x00f81a95, 0x3a1fd4dc, 0x353c89a9, 0x50a1db8c, 0xa58d0e29,
      0xbd59bad0, 0x3fb3bdff}},
    {10,
     {0xa5ff2327, 0x0c5c2ae5, 0x116f0763, 0xb40203f1, 0xe7982d37, 0x356c1448,
      0x7aefffe3, 0x2e6edfe0}},
    {11,
     {0x5807501c, 0x16d92296, 0xf116f1b1, 0x8f78cbef, 0x0e0e81f3, 0x6229e62b,
      0x8c4b9d1d, 0x44664087}},
    {12,
     {0x2864630b, 0x9851a3cb, 0xa8a279f5, 0x8296d0d5, 0x489f99ff, 0xd01f1122,
      0x2fa2abe0, 0x8cefce2c}},
    {13,
     {0x9dbcf3b7, 0x7b64db5e, 0x1a12faca, 0xf0278cf6, 0xf4ed59a8, 0xd641e1f5,
      0xb98474b0, 0xd8032f78}},
};
static bool recognized(const Text *t, Known *found) {
  const uint32_t size = t->size - t->entry;
  uint32_t is[8];
  digest(t->text + t->entry, size, is);
  for (unsigned k = 0; k < sizeof known_runtime / sizeof *known_runtime; k++)
    if (size == known_runtime[k].size &&
        !memcmp(is, known_runtime[k].digest, sizeof is)) {
      *found = known_runtime[k];
      return true;
    }
  for (unsigned k = 0; k < sizeof known_store_linux / sizeof *known_store_linux;
       k++) {
    const Known *base = &known_runtime[known_store_linux[k].like];
    const uint32_t store_at = base->size + LINUX_STORE_CALL;
    if (size != store_at + LINUX_STORE ||
        memcmp(is, known_store_linux[k].digest, sizeof is))
      continue;
    *found = *base;
    found->main += LINUX_STORE_CALL;
    for (unsigned j = 0; j < ROUTINES; j++)
      found->routine[j] += found->routine[j] ? LINUX_STORE_CALL : 0;
    found->routine[ROUTINE_STORE_READ] = store_at + LINUX_STORE_READ;
    found->routine[ROUTINE_STORE_COMMIT] = store_at + LINUX_STORE_COMMIT;
    return true;
  }
  return false;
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
  WITH_STORE = 5,
  WITH_QUEUE_STORE = 12,
  STORE_INIT_CALL = 5,
  STORE_READ_OFF = 0x116,
  STORE_COMMIT_OFF = 0x27e,
  CALL_BYTES = 5,
  CALLS = 96,
  LONGEST = 10240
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
/* macOS x86_64 store publication runtimes (ADR 038), layered over
   known_runtime[6..13] with STORE_INIT_CALL and x64_darwin_entry store slots. */
static const struct {
  unsigned char like;
  uint32_t size, digest[8];
} known_store_darwin[] = {
    {6,
     4010,
     {0x46eceafc, 0x4ac6f13a, 0x4af12149, 0x8ec33a7f, 0x0be458db, 0x1148a001,
      0x3300c5f7, 0xa3853aff}},
    {7,
     4010,
     {0x0ee2e25f, 0xf2168d66, 0x8f1004c3, 0xb958e6ec, 0x9b215534, 0xf40a7286,
      0x9ad45767, 0xf9f540d4}},
    {10,
     6691,
     {0xa3f3707f, 0x5ce8549d, 0xc37640ac, 0x91b7cc87, 0xcfd995dc, 0x10aede50,
      0xe5bc388c, 0xd0f8de7a}},
    {11,
     6691,
     {0x198d72c5, 0x781d260f, 0x989ee6b4, 0x5d3bbbca, 0x90a19f7a, 0x41918094,
      0xf6e82e2c, 0xf74aec5d}},
    {8,
     4462,
     {0x5f09ceed, 0x0835cf58, 0x1046e759, 0x297c42a3, 0x974b52d5, 0x79b8ed58,
      0x505118a2, 0x8d8f851a}},
    {9,
     4462,
     {0x24253bed, 0xbf76e973, 0x3147abc7, 0xa873b119, 0x907630d5, 0x752823a5,
      0xc1b923b9, 0x8094fdcd}},
    {12,
     7143,
     {0x36cbcaed, 0xbf4df4f2, 0xa5179841, 0xadf840c7, 0x5571cffd, 0xf5d87e33,
      0x77d9804b, 0xe164456c}},
    {13,
     7143,
     {0xdca9f799, 0x5c8b4f3e, 0xf88a0a03, 0x22c70497, 0x68213a18, 0x84ce7cc5,
      0x23bf872e, 0xc561c4e3}}};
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
/* The store is behind all else, and nothing before it moves. */
enum {
  ARM64_STORE = 0x84c,
  ARM64_STORE_READ = 0x134,
  ARM64_STORE_COMMIT = 0x330
};
static const Stored known_store_arm64[] = {
    {6,
     {0x82b4291b, 0x4982ef0f, 0xc2655092, 0x80db3218, 0x417560ba, 0x6937c6ad,
      0x26aa64df, 0x5c4381df}},
    {7,
     {0x8082daee, 0x1a8e3a0b, 0x687a96e7, 0x024d77dc, 0xb4de1499, 0x47a8cb08,
      0xf11e98d3, 0xf225d246}},
    {8,
     {0xb3c465bd, 0xbc73440a, 0xe1631385, 0x5806f8ab, 0x047f82c5, 0xcfc5505c,
      0x59146084, 0x93ee85bc}},
    {9,
     {0xc7c38df2, 0x8dc842b1, 0xe27dcd43, 0x0330cb43, 0xda40e481, 0x304a9d4b,
      0xb0395fe7, 0x0d7c7921}},
    {10,
     {0xeee6cc17, 0xaae43a74, 0xb70a83a0, 0xf925081f, 0x1c44a14f, 0x6f3f5df1,
      0x0881579d, 0xc00be67d}},
    {11,
     {0xdf01d157, 0x61c9783f, 0x9772121c, 0x9f7a16d7, 0x9c8c634e, 0xa07da759,
      0xbb784a70, 0x65b04399}},
    {12,
     {0x167124d7, 0x086562f0, 0xd2c0bb19, 0xe1dba6f3, 0x3e1371e8, 0x702ce756,
      0xc8a57b14, 0x67b907ec}},
    {13,
     {0x32bd2f0e, 0xab774b64, 0xcda61295, 0x0665c4ec, 0x930038ee, 0xcce53ebe,
      0xa8fba4a3, 0xbea0f30a}},
};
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
  for (unsigned k = 0; k < sizeof known_store_arm64 / sizeof *known_store_arm64;
       k++) {
    const Known *base = &known_arm64[known_store_arm64[k].like];
    if (t->size - t->entry != base->size + ARM64_STORE ||
        memcmp(is, known_store_arm64[k].digest, sizeof is))
      continue;
    *found = *base;
    found->routine[ROUTINE_STORE_READ] = base->size + ARM64_STORE_READ;
    found->routine[ROUTINE_STORE_COMMIT] = base->size + ARM64_STORE_COMMIT;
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
  for (unsigned k = 0;
       k < sizeof known_store_darwin / sizeof *known_store_darwin; k++)
    if (size == known_store_darwin[k].size &&
        !memcmp(is, known_store_darwin[k].digest, sizeof is)) {
      const Known *base = &known_runtime[known_store_darwin[k].like];
      *found = *base;
      const uint32_t entry_shift =
          base->routine[ROUTINE_LISTEN] ? WITH_QUEUE_STORE : WITH_STORE;
      const uint32_t shift = entry_shift + STORE_INIT_CALL;
      found->main += shift;
      for (unsigned j = 0; j < ROUTINES; j++)
        found->routine[j] += found->routine[j] ? shift : 0;
      const uint32_t store_at = entry_shift + base->size + STORE_INIT_CALL;
      found->routine[ROUTINE_STORE_READ] = store_at + STORE_READ_OFF;
      found->routine[ROUTINE_STORE_COMMIT] = store_at + STORE_COMMIT_OFF;
      return true;
    }
  return false;
}
/* The parts of std::random, std::time and std::config (ADR 039), which stand
   behind a runtime in this order. Each is known by itself, with its one call of
   the system on macOS, so a part that is missing, twice or not asked for leaves
   a runtime that nobody reviewed. */
enum { AMBIENT = SETTING - ENTROPY + 1 };
static const struct {
  uint32_t size, digest[8];
} known_ambient[3][AMBIENT] = {
    /* x86-64 for Linux */
    {{83,
      {0xc51ad9d0, 0x11dfaf88, 0xb0b149e8, 0x634558ae, 0x49f83006, 0x290fb38a,
       0x3f9efab0, 0x3bdcf7e4}},
     {61,
      {0xde87d913, 0x85f08fd4, 0x72fa90da, 0x4338f638, 0x5f133abd, 0xc393939d,
       0x3d6f0894, 0x53e77a81}},
     {234,
      {0x14ceb2dd, 0x2a5d7518, 0xd59101cc, 0xc08e3550, 0x8f2e3e60, 0x9f51d533,
       0x6d91b78e, 0xefbe379f}}},
    /* x86-64 for macOS */
    {{100,
      {0xa3f66d49, 0x05ecede6, 0x540b0d25, 0x8a7b75e3, 0xda46da6b, 0x42127999,
       0x6e1328f6, 0xe46c81db}},
     {63,
      {0x62760f3f, 0xf41c06df, 0x9e6de386, 0x8ab4c9e5, 0xe3b6ea99, 0x7d6bedab,
       0xad18e80e, 0xf2a4fa6f}},
     {261,
      {0xe80a454e, 0xe43ca7e1, 0xb52b4f17, 0xb6db8af1, 0x9626af70, 0x287358dd,
       0x4f44b5d4, 0x98221c02}}},
    /* ARM64 for macOS */
    {{108,
      {0x294df01b, 0x661a636d, 0xdd6cc8c1, 0xfe5d96b2, 0xe63fa522, 0x916424ea,
       0x968ddfcb, 0x0c319396}},
     {80,
      {0x3820be14, 0x86007bc6, 0x6130016e, 0xed3ba6e6, 0xd2919ec0, 0x41ff15c1,
       0x2e418209, 0x61203731}},
     {316,
      {0x2ba8645f, 0x0940f672, 0xcc139071, 0xf7263cfc, 0x4723eb52, 0x572501e3,
       0xa58e7da3, 0x3f85f261}}}};
/* Takes from the end of a text the parts that the operations of its program
   need, and says where they are. */
static bool cut_ambient(Text *t, uint32_t at[AMBIENT]) {
  const unsigned machine = t->isa == ISA_AARCH64 ? 2 : t->system == OS_MACOS;
  bool used[AMBIENT] = {false};
  for (unsigned j = 0; t->p && j < t->p->count; j++)
    if (is_ambient(t->p->ins[j].op))
      used[t->p->ins[j].op - ENTROPY] = true;
  for (unsigned k = AMBIENT; k-- > 0;) {
    const uint32_t size = known_ambient[machine][k].size;
    at[k] = 0;
    if (!used[k])
      continue;
    if (t->size - t->entry < size)
      return false;
    Text part = *t;
    part.entry = t->size - size;
    while (t->nlinks && t->links[t->nlinks - 1].at >= part.entry)
      t->nlinks--;
    part.links = t->nlinks < part.nlinks ? t->links + t->nlinks : NULL;
    part.nlinks -= t->nlinks;
    uint32_t is[8];
    if (!with_calls(&part, is) ||
        memcmp(is, known_ambient[machine][k].digest, sizeof is))
      return false;
    at[k] = t->size = part.entry;
  }
  return true;
}
bool witness_runtime(const Text *whole, uint32_t routine[ROUTINES]) {
  Text base = *whole;
  const Text *t = &base;
  uint32_t ambient[AMBIENT];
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
  if (!cut_ambient(&base, ambient))
    return false;
  Known here;
  const Known *runtime = &here;
  if (t->system == OS_LINUX ? arm64 || !recognized(t, &here)
                            : t->system != OS_MACOS ||
                                  !(arm64 ? recognized_arm64
                                          : recognized_darwin)(t, &here))
    return false;
  /* One that ends the process in the other way is not what was asked for. */
  if (runtime->mode != t->mode ||
      !runtime->routine[ROUTINE_RETURN] == library || !permitted(t->p, runtime))
    return false;
  /* The runtime calls main and nothing else of the program, and that of a
     library nothing. Only a runtime calls the system. */
  uint32_t mains = 0;
  for (uint32_t k = 0; k < whole->nlinks; k++) {
    const Link *l = &whole->links[k];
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
  for (unsigned k = 0; k < AMBIENT; k++)
    routine[ROUTINE_ENTROPY + k] = ambient[k];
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
