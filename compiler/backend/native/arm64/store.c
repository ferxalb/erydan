/* What the runtime for macOS on ARM64 has for std::store (ADR 038): the routine
   that opens the directory before main, and those that read and publish its
   snapshot. Its source is ../store_source.c, which says what they promise.
   runtime.c puts it behind the other parts and calls its first routine in place
   of the one that ignores signals, which that routine does too. The descriptor
   of the directory is in the word of the state at 0x128, which no other part
   uses.

   No witness reads these words. They are part of what is trusted, and the check
   of the object knows them by their digest. The suite `store` follows them
   against a model of the directory. */
#include "backend/native/arm64/arm64.h"
static const uint32_t store[] = {
    /* store_ready */
    0xa9bf7bfd, /* 0: stp x29, x30, [sp, #-0x10]! */
    0xaa1803e3, /* 4: mov x3, x24 */
    0x94000004, /* 8: bl 0x18 */
    0xaa0003e8, /* c: mov x8, x0 */
    0xa8c17bfd, /* 10: ldp x29, x30, [sp], #0x10 */
    0xd65f03c0, /* 14: ret */
    /* store_ready_body */
    0xd10143ff, /* 18: sub sp, sp, #0x50 */
    0xa90257f6, /* 1c: stp x22, x21, [sp, #0x20] */
    0xa9034ff4, /* 20: stp x20, x19, [sp, #0x30] */
    0xa9047bfd, /* 24: stp x29, x30, [sp, #0x40] */
    0x910103fd, /* 28: add x29, sp, #0x40 */
    0xaa0303f3, /* 2c: mov x19, x3 */
    0x52800028, /* 30: mov w8, #0x1 */
    0xf9000be8, /* 34: str x8, [sp, #0x10] */
    0xf9000fff, /* 38: str xzr, [sp, #0x18] */
    0x910043f5, /* 3c: add x21, sp, #0x10 */
    0x910043e1, /* 40: add x1, sp, #0x10 */
    0x528001a0, /* 44: mov w0, #0xd */
    0xd2800002, /* 48: mov x2, #0x0 */
    0x94000000, /* 4c: bl _sigaction */
    0x910043e1, /* 50: add x1, sp, #0x10 */
    0x52800320, /* 54: mov w0, #0x19 */
    0xd2800002, /* 58: mov x2, #0x0 */
    0x94000000, /* 5c: bl _sigaction */
    0x12800008, /* 60: mov w8, #-0x1 */
    0xb9012a68, /* 64: str w8, [x19, #0x128] */
    0xa9542269, /* 68: ldp x9, x8, [x19, #0x140] */
    0x8b090d08, /* 6c: add x8, x8, x9, lsl #3 */
    0xf8408d14, /* 70: ldr x20, [x8, #0x8]! */
    0xb4000314, /* 74: cbz x20, 0xd4 */
    0xd28a48a9, /* 78: mov x9, #0x5245 */
    0xf2a88b29, /* 7c: movk x9, #0x4459, lsl #16 */
    0xf2c9c829, /* 80: movk x9, #0x4e41, lsl #32 */
    0xf2ea6be9, /* 84: movk x9, #0x535f, lsl #48 */
    0xd289ea8a, /* 88: mov x10, #0x4f54 */
    0xf2a8aa4a, /* 8c: movk x10, #0x4552, lsl #16 */
    0xf2c88bea, /* 90: movk x10, #0x445f, lsl #32 */
    0xf2ea492a, /* 94: movk x10, #0x5249, lsl #48 */
    0xd280000b, /* 98: mov x11, #0x0 */
    0xf9000be9, /* 9c: str x9, [sp, #0x10] */
    0xf9000fea, /* a0: str x10, [sp, #0x18] */
    0x386b6a8c, /* a4: ldrb w12, [x20, x11] */
    0x386b6aad, /* a8: ldrb w13, [x21, x11] */
    0x6b0d019f, /* ac: cmp w12, w13 */
    0x540000e1, /* b0: b.ne 0xcc */
    0x9100056b, /* b4: add x11, x11, #0x1 */
    0xf100417f, /* b8: cmp x11, #0x10 */
    0x54ffff41, /* bc: b.ne 0xa4 */
    0x3940428b, /* c0: ldrb w11, [x20, #0x10] */
    0x7100f57f, /* c4: cmp w11, #0x3d */
    0x54000100, /* c8: b.eq 0xe8 */
    0xf8408d14, /* cc: ldr x20, [x8, #0x8]! */
    0xb5fffe54, /* d0: cbnz x20, 0x98 */
    0xa9447bfd, /* d4: ldp x29, x30, [sp, #0x40] */
    0xa9434ff4, /* d8: ldp x20, x19, [sp, #0x30] */
    0xa94257f6, /* dc: ldp x22, x21, [sp, #0x20] */
    0x910143ff, /* e0: add sp, sp, #0x50 */
    0xd65f03c0, /* e4: ret */
    0x38411e88, /* e8: ldrb w8, [x20, #0x11]! */
    0x34ffff48, /* ec: cbz w8, 0xd4 */
    0x52803015, /* f0: mov w21, #0x180 */
    0xf90003f5, /* f4: str x21, [sp] */
    0x12800020, /* f8: mov w0, #-0x2 */
    0xaa1403e1, /* fc: mov x1, x20 */
    0x52802002, /* 100: mov w2, #0x100 */
    0x72a02202, /* 104: movk w2, #0x110, lsl #16 */
    0x94000000, /* 108: bl _openat */
    0x36f80100, /* 10c: tbz w0, #0x1f, 0x12c */
    0x94000000, /* 110: bl ___error */
    0xb9400008, /* 114: ldr w8, [x0] */
    0x7100111f, /* 118: cmp w8, #0x4 */
    0x54fffec0, /* 11c: b.eq 0xf4 */
    0x7100011f, /* 120: cmp w8, #0x0 */
    0x54fffd8c, /* 124: b.gt 0xd4 */
    0x4b0803e0, /* 128: neg w0, w8 */
    0xb9012a60, /* 12c: str w0, [x19, #0x128] */
    0x17ffffe9, /* 130: b 0xd4 */
    /* store_read */
    0xa9bf7bfd, /* 134: stp x29, x30, [sp, #-0x10]! */
    0xaa1803e3, /* 138: mov x3, x24 */
    0x94000004, /* 13c: bl 0x14c */
    0xaa0003e8, /* 140: mov x8, x0 */
    0xa8c17bfd, /* 144: ldp x29, x30, [sp], #0x10 */
    0xd65f03c0, /* 148: ret */
    /* store_read_body */
    0xd103c3ff, /* 14c: sub sp, sp, #0xf0 */
    0xa90a67fa, /* 150: stp x26, x25, [sp, #0xa0] */
    0xa90b5ff8, /* 154: stp x24, x23, [sp, #0xb0] */
    0xa90c57f6, /* 158: stp x22, x21, [sp, #0xc0] */
    0xa90d4ff4, /* 15c: stp x20, x19, [sp, #0xd0] */
    0xa90e7bfd, /* 160: stp x29, x30, [sp, #0xe0] */
    0x910383fd, /* 164: add x29, sp, #0xe0 */
    0xaa0003f5, /* 168: mov x21, x0 */
    0xb9412860, /* 16c: ldr w0, [x3, #0x128] */
    0x37f80600, /* 170: tbnz w0, #0x1f, 0x230 */
    0xaa0103f4, /* 174: mov x20, x1 */
    0x528ca5c1, /* 178: mov w1, #0x652e */
    0x72af2e41, /* 17c: movk w1, #0x7972, lsl #16 */
    0x52802082, /* 180: mov w2, #0x104 */
    0x72a02042, /* 184: movk w2, #0x102, lsl #16 */
    0x9400004a, /* 188: bl 0x2b0 */
    0xaa0003f3, /* 18c: mov x19, x0 */
    0xb7f80540, /* 190: tbnz x0, #0x3f, 0x238 */
    0x910043e1, /* 194: add x1, sp, #0x10 */
    0xaa1303e0, /* 198: mov x0, x19 */
    0x94000000, /* 19c: bl _fstat */
    0xd2800016, /* 1a0: mov x22, #0x0 */
    0x79c02be8, /* 1a4: ldrsh w8, [sp, #0x14] */
    0x31401d1f, /* 1a8: cmn w8, #0x7, lsl #12 */
    0x528000a9, /* 1ac: mov w9, #0x5 */
    0x1a89b3e9, /* 1b0: csel w9, wzr, w9, lt */
    0x528000ca, /* 1b4: mov w10, #0x6 */
    0x7100001f, /* 1b8: cmp w0, #0x0 */
    0x1a8a0137, /* 1bc: csel w23, w9, w10, eq */
    0x35000500, /* 1c0: cbnz w0, 0x260 */
    0x31401d1f, /* 1c4: cmn w8, #0x7, lsl #12 */
    0x540004ca, /* 1c8: b.ge 0x260 */
    0xd2800016, /* 1cc: mov x22, #0x0 */
    0x91003ff8, /* 1d0: add x24, sp, #0xf */
    0xeb160288, /* 1d4: subs x8, x20, x22 */
    0x8b1602a9, /* 1d8: add x9, x21, x22 */
    0x9a890301, /* 1dc: csel x1, x24, x9, eq */
    0x9a9f1502, /* 1e0: csinc x2, x8, xzr, ne */
    0xaa1303e0, /* 1e4: mov x0, x19 */
    0x94000000, /* 1e8: bl _read */
    0xb6f80080, /* 1ec: tbz x0, #0x3f, 0x1fc */
    0x94000000, /* 1f0: bl ___error */
    0xb9800008, /* 1f4: ldrsw x8, [x0] */
    0xcb0803e0, /* 1f8: neg x0, x8 */
    0x52800019, /* 1fc: mov w25, #0x0 */
    0xb100101f, /* 200: cmn x0, #0x4 */
    0x54000100, /* 204: b.eq 0x224 */
    0xb40002e0, /* 208: cbz x0, 0x264 */
    0xb7f80480, /* 20c: tbnz x0, #0x3f, 0x29c */
    0xeb16029f, /* 210: cmp x20, x22 */
    0x9a8003e8, /* 214: csel x8, xzr, x0, eq */
    0x8b160116, /* 218: add x22, x8, x22 */
    0x54000460, /* 21c: b.eq 0x2a8 */
    0xaa1703f9, /* 220: mov x25, x23 */
    0x52800017, /* 224: mov w23, #0x0 */
    0x34fffd79, /* 228: cbz w25, 0x1d4 */
    0x1400000e, /* 22c: b 0x264 */
    0xd2c000c0, /* 230: mov x0, #0x600000000 */
    0x14000013, /* 234: b 0x280 */
    0xd2c00028, /* 238: mov x8, #0x100000000 */
    0xb1001a7f, /* 23c: cmn x19, #0x6 */
    0x928007a9, /* 240: mov x9, #-0x3e */
    0xfa491264, /* 244: ccmp x19, x9, #0x4, ne */
    0xd2c000c9, /* 248: mov x9, #0x600000000 */
    0xd2c000aa, /* 24c: mov x10, #0x500000000 */
    0x9a890149, /* 250: csel x9, x10, x9, eq */
    0xb1000a7f, /* 254: cmn x19, #0x2 */
    0x9a890100, /* 258: csel x0, x8, x9, eq */
    0x14000009, /* 25c: b 0x280 */
    0xaa1703f9, /* 260: mov x25, x23 */
    0xaa1303e0, /* 264: mov x0, x19 */
    0x94000000, /* 268: bl _close */
    0x7100001f, /* 26c: cmp w0, #0x0 */
    0x7a401b20, /* 270: ccmp w25, #0x0, #0x0, ne */
    0xaa1982c8, /* 274: orr x8, x22, x25, lsl #32 */
    0xd2c000c9, /* 278: mov x9, #0x600000000 */
    0x9a891100, /* 27c: csel x0, x8, x9, ne */
    0xa94e7bfd, /* 280: ldp x29, x30, [sp, #0xe0] */
    0xa94d4ff4, /* 284: ldp x20, x19, [sp, #0xd0] */
    0xa94c57f6, /* 288: ldp x22, x21, [sp, #0xc0] */
    0xa94b5ff8, /* 28c: ldp x24, x23, [sp, #0xb0] */
    0xa94a67fa, /* 290: ldp x26, x25, [sp, #0xa0] */
    0x9103c3ff, /* 294: add sp, sp, #0xf0 */
    0xd65f03c0, /* 298: ret */
    0xd2800016, /* 29c: mov x22, #0x0 */
    0x528000d9, /* 2a0: mov w25, #0x6 */
    0x17fffff0, /* 2a4: b 0x264 */
    0x52800059, /* 2a8: mov w25, #0x2 */
    0x17ffffee, /* 2ac: b 0x264 */
    /* opened */
    0xd10143ff, /* 2b0: sub sp, sp, #0x50 */
    0xa90257f6, /* 2b4: stp x22, x21, [sp, #0x20] */
    0xa9034ff4, /* 2b8: stp x20, x19, [sp, #0x30] */
    0xa9047bfd, /* 2bc: stp x29, x30, [sp, #0x40] */
    0x910103fd, /* 2c0: add x29, sp, #0x40 */
    0xaa0203f3, /* 2c4: mov x19, x2 */
    0xaa0003f4, /* 2c8: mov x20, x0 */
    0xd28dce68, /* 2cc: mov x8, #0x6e73 */
    0xf2ae0c28, /* 2d0: movk x8, #0x7061, lsl #16 */
    0xf2cd0e68, /* 2d4: movk x8, #0x6873, lsl #32 */
    0xf2ee8de8, /* 2d8: movk x8, #0x746f, lsl #48 */
    0xf9000be8, /* 2dc: str x8, [sp, #0x10] */
    0xf9000fe1, /* 2e0: str x1, [sp, #0x18] */
    0x52803015, /* 2e4: mov w21, #0x180 */
    0xf90003f5, /* 2e8: str x21, [sp] */
    0x910043e1, /* 2ec: add x1, sp, #0x10 */
    0xaa1403e0, /* 2f0: mov x0, x20 */
    0xaa1303e2, /* 2f4: mov x2, x19 */
    0x94000000, /* 2f8: bl _openat */
    0x36f800e0, /* 2fc: tbz w0, #0x1f, 0x318 */
    0x94000000, /* 300: bl ___error */
    0xb9800008, /* 304: ldrsw x8, [x0] */
    0x7100111f, /* 308: cmp w8, #0x4 */
    0x54fffee0, /* 30c: b.eq 0x2e8 */
    0xcb0803e0, /* 310: neg x0, x8 */
    0x14000002, /* 314: b 0x31c */
    0x2a0003e0, /* 318: mov w0, w0 */
    0xa9447bfd, /* 31c: ldp x29, x30, [sp, #0x40] */
    0xa9434ff4, /* 320: ldp x20, x19, [sp, #0x30] */
    0xa94257f6, /* 324: ldp x22, x21, [sp, #0x20] */
    0x910143ff, /* 328: add sp, sp, #0x50 */
    0xd65f03c0, /* 32c: ret */
    /* store_commit */
    0xa9bf7bfd, /* 330: stp x29, x30, [sp, #-0x10]! */
    0xaa1803e3, /* 334: mov x3, x24 */
    0x94000004, /* 338: bl 0x348 */
    0xaa0003e8, /* 33c: mov x8, x0 */
    0xa8c17bfd, /* 340: ldp x29, x30, [sp], #0x10 */
    0xd65f03c0, /* 344: ret */
    /* store_commit_body */
    0xb100041f, /* 348: cmn x0, #0x1 */
    0x540004c0, /* 34c: b.eq 0x3e4 */
    0xd106c3ff, /* 350: sub sp, sp, #0x1b0 */
    0xa9156ffc, /* 354: stp x28, x27, [sp, #0x150] */
    0xa91667fa, /* 358: stp x26, x25, [sp, #0x160] */
    0xa9175ff8, /* 35c: stp x24, x23, [sp, #0x170] */
    0xa91857f6, /* 360: stp x22, x21, [sp, #0x180] */
    0xa9194ff4, /* 364: stp x20, x19, [sp, #0x190] */
    0xa91a7bfd, /* 368: stp x29, x30, [sp, #0x1a0] */
    0x910683fd, /* 36c: add x29, sp, #0x1a0 */
    0xaa0303f4, /* 370: mov x20, x3 */
    0xaa0203f3, /* 374: mov x19, x2 */
    0xaa0103f6, /* 378: mov x22, x1 */
    0xaa0003f7, /* 37c: mov x23, x0 */
    0xaa0103e0, /* 380: mov x0, x1 */
    0xaa0203e1, /* 384: mov x1, x2 */
    0x940000e7, /* 388: bl 0x724 */
    0x910006e8, /* 38c: add x8, x23, #0x1 */
    0xeb08001f, /* 390: cmp x0, x8 */
    0x540002c1, /* 394: b.ne 0x3ec */
    0xb9412a95, /* 398: ldr w21, [x20, #0x128] */
    0x37f802d5, /* 39c: tbnz w21, #0x1f, 0x3f4 */
    0x52802099, /* 3a0: mov w25, #0x104 */
    0x72a02059, /* 3a4: movk w25, #0x102, lsl #16 */
    0x52804028, /* 3a8: mov w8, #0x201 */
    0xd28d85c1, /* 3ac: mov x1, #0x6c2e */
    0xf2ac6de1, /* 3b0: movk x1, #0x636f, lsl #16 */
    0xf2c00d61, /* 3b4: movk x1, #0x6b, lsl #32 */
    0x2a080322, /* 3b8: orr w2, w25, w8 */
    0xaa1503e0, /* 3bc: mov x0, x21 */
    0x97ffffbc, /* 3c0: bl 0x2b0 */
    0xaa0003f4, /* 3c4: mov x20, x0 */
    0xb7f82200, /* 3c8: tbnz x0, #0x3f, 0x808 */
    0x910023e1, /* 3cc: add x1, sp, #0x8 */
    0xaa1403e0, /* 3d0: mov x0, x20 */
    0x94000000, /* 3d4: bl _fstat */
    0x34000200, /* 3d8: cbz w0, 0x418 */
    0x528000d8, /* 3dc: mov w24, #0x6 */
    0x1400007f, /* 3e0: b 0x5dc */
    0xd2c000a0, /* 3e4: mov x0, #0x500000000 */
    0xd65f03c0, /* 3e8: ret */
    0xd2c000a0, /* 3ec: mov x0, #0x500000000 */
    0x14000084, /* 3f0: b 0x600 */
    0xd2c000c0, /* 3f4: mov x0, #0x600000000 */
    0x14000082, /* 3f8: b 0x600 */
    0xb1001a9f, /* 3fc: cmn x20, #0x6 */
    0x928007a8, /* 400: mov x8, #-0x3e */
    0xfa481284, /* 404: ccmp x20, x8, #0x4, ne */
    0xd2c000c8, /* 408: mov x8, #0x600000000 */
    0xd2c000a9, /* 40c: mov x9, #0x500000000 */
    0x9a880120, /* 410: csel x0, x9, x8, eq */
    0x1400007b, /* 414: b 0x600 */
    0x79c01be8, /* 418: ldrsh w8, [sp, #0xc] */
    0x31401d1f, /* 41c: cmn w8, #0x7, lsl #12 */
    0x54000dca, /* 420: b.ge 0x5d8 */
    0xaa1403e0, /* 424: mov x0, x20 */
    0x528000c1, /* 428: mov w1, #0x6 */
    0x94000000, /* 42c: bl _flock */
    0x37f80060, /* 430: tbnz w0, #0x1f, 0x43c */
    0x2a0003e8, /* 434: mov w8, w0 */
    0x14000004, /* 438: b 0x448 */
    0x94000000, /* 43c: bl ___error */
    0xb9800008, /* 440: ldrsw x8, [x0] */
    0xcb0803e8, /* 444: neg x8, x8 */
    0xb100111f, /* 448: cmn x8, #0x4 */
    0x54fffec0, /* 44c: b.eq 0x424 */
    0xb5000248, /* 450: cbnz x8, 0x498 */
    0x528ca5dc, /* 454: mov w28, #0x652e */
    0x72af2e5c, /* 458: movk w28, #0x7972, lsl #16 */
    0xaa1503e0, /* 45c: mov x0, x21 */
    0x528ca5c1, /* 460: mov w1, #0x652e */
    0x72af2e41, /* 464: movk w1, #0x7972, lsl #16 */
    0x52802082, /* 468: mov w2, #0x104 */
    0x72a02042, /* 46c: movk w2, #0x102, lsl #16 */
    0x97ffff90, /* 470: bl 0x2b0 */
    0xaa0003f8, /* 474: mov x24, x0 */
    0xb7f801a0, /* 478: tbnz x0, #0x3f, 0x4ac */
    0x9102e3e1, /* 47c: add x1, sp, #0xb8 */
    0xaa1803e0, /* 480: mov x0, x24 */
    0x94000000, /* 484: bl _fstat */
    0x340001a0, /* 488: cbz w0, 0x4bc */
    0x5280003a, /* 48c: mov w26, #0x1 */
    0x528000db, /* 490: mov w27, #0x6 */
    0x14000032, /* 494: b 0x55c */
    0xb1008d1f, /* 498: cmn x8, #0x23 */
    0x528000c8, /* 49c: mov w8, #0x6 */
    0x52800069, /* 4a0: mov w9, #0x3 */
    0x1a880138, /* 4a4: csel w24, w9, w8, eq */
    0x1400004d, /* 4a8: b 0x5dc */
    0xb1000b1f, /* 4ac: cmn x24, #0x2 */
    0x54000421, /* 4b0: b.ne 0x534 */
    0xd2800000, /* 4b4: mov x0, #0x0 */
    0x14000035, /* 4b8: b 0x58c */
    0x79c17be8, /* 4bc: ldrsh w8, [sp, #0xbc] */
    0x5280003a, /* 4c0: mov w26, #0x1 */
    0x528000bb, /* 4c4: mov w27, #0x5 */
    0x31401d1f, /* 4c8: cmn w8, #0x7, lsl #12 */
    0x5400048a, /* 4cc: b.ge 0x55c */
    0xf9408fe8, /* 4d0: ldr x8, [sp, #0x118] */
    0xf100811f, /* 4d4: cmp x8, #0x20 */
    0x5400042b, /* 4d8: b.lt 0x55c */
    0x5280001c, /* 4dc: mov w28, #0x0 */
    0x910263fa, /* 4e0: add x26, sp, #0x98 */
    0x5280041b, /* 4e4: mov w27, #0x20 */
    0x8b3c4341, /* 4e8: add x1, x26, w28, uxtw */
    0x4b1c0362, /* 4ec: sub w2, w27, w28 */
    0xaa1803e0, /* 4f0: mov x0, x24 */
    0x94000000, /* 4f4: bl _read */
    0xb6f80100, /* 4f8: tbz x0, #0x3f, 0x518 */
    0x94000000, /* 4fc: bl ___error */
    0xb9800008, /* 500: ldrsw x8, [x0] */
    0x7100111f, /* 504: cmp w8, #0x4 */
    0x540000c0, /* 508: b.eq 0x520 */
    0x7100011f, /* 50c: cmp w8, #0x0 */
    0x5400104c, /* 510: b.gt 0x718 */
    0xcb0803e0, /* 514: neg x0, x8 */
    0xb40001a0, /* 518: cbz x0, 0x54c */
    0x0b00039c, /* 51c: add w28, w28, w0 */
    0x7100839f, /* 520: cmp w28, #0x20 */
    0x54fffe23, /* 524: b.lo 0x4e8 */
    0x5280001b, /* 528: mov w27, #0x0 */
    0x5280001a, /* 52c: mov w26, #0x0 */
    0x14000009, /* 530: b 0x554 */
    0xb1001b1f, /* 534: cmn x24, #0x6 */
    0x928007a8, /* 538: mov x8, #-0x3e */
    0xfa481304, /* 53c: ccmp x24, x8, #0x4, ne */
    0x528000a8, /* 540: mov w8, #0x5 */
    0x1a880518, /* 544: cinc w24, w8, ne */
    0x14000025, /* 548: b 0x5dc */
    0x5280003a, /* 54c: mov w26, #0x1 */
    0x528000bb, /* 550: mov w27, #0x5 */
    0x528ca5dc, /* 554: mov w28, #0x652e */
    0x72af2e5c, /* 558: movk w28, #0x7972, lsl #16 */
    0xaa1803e0, /* 55c: mov x0, x24 */
    0x94000000, /* 560: bl _close */
    0x7100001f, /* 564: cmp w0, #0x0 */
    0x1a9f1748, /* 568: csinc w8, w26, wzr, ne */
    0x7100011f, /* 56c: cmp w8, #0x0 */
    0x528000c8, /* 570: mov w8, #0x6 */
    0x1a881378, /* 574: csel w24, w27, w8, ne */
    0x35000338, /* 578: cbnz w24, 0x5dc */
    0xf9408fe1, /* 57c: ldr x1, [sp, #0x118] */
    0x910263e0, /* 580: add x0, sp, #0x98 */
    0x94000068, /* 584: bl 0x724 */
    0xb4000280, /* 588: cbz x0, 0x5d8 */
    0xeb17001f, /* 58c: cmp x0, x23 */
    0x54000481, /* 590: b.ne 0x620 */
    0xd28dce68, /* 594: mov x8, #0x6e73 */
    0xf2ae0c28, /* 598: movk x8, #0x7061, lsl #16 */
    0xf2cd0e68, /* 59c: movk x8, #0x6873, lsl #32 */
    0xf2ee8de8, /* 5a0: movk x8, #0x746f, lsl #48 */
    0xf9004fe8, /* 5a4: str x8, [sp, #0x98] */
    0x528e85c9, /* 5a8: mov w9, #0x742e */
    0x72ae0da9, /* 5ac: movk w9, #0x706d, lsl #16 */
    0xf9005fe8, /* 5b0: str x8, [sp, #0xb8] */
    0xf90063e9, /* 5b4: str x9, [sp, #0xc0] */
    0xf90053fc, /* 5b8: str x28, [sp, #0xa0] */
    0x9102e3e1, /* 5bc: add x1, sp, #0xb8 */
    0xaa1503e0, /* 5c0: mov x0, x21 */
    0x52800002, /* 5c4: mov w2, #0x0 */
    0x94000000, /* 5c8: bl _unlinkat */
    0x37f802e0, /* 5cc: tbnz w0, #0x1f, 0x628 */
    0x2a0003e8, /* 5d0: mov w8, w0 */
    0x14000018, /* 5d4: b 0x634 */
    0x528000b8, /* 5d8: mov w24, #0x5 */
    0xaa1403e0, /* 5dc: mov x0, x20 */
    0x94000000, /* 5e0: bl _close */
    0x7100031f, /* 5e4: cmp w24, #0x0 */
    0x7a400804, /* 5e8: ccmp w0, #0x0, #0x4, eq */
    0x528000e8, /* 5ec: mov w8, #0x7 */
    0x1a880308, /* 5f0: csel w8, w24, w8, eq */
    0xd3607d09, /* 5f4: lsl x9, x8, #32 */
    0x7100011f, /* 5f8: cmp w8, #0x0 */
    0x9a890260, /* 5fc: csel x0, x19, x9, eq */
    0xa95a7bfd, /* 600: ldp x29, x30, [sp, #0x1a0] */
    0xa9594ff4, /* 604: ldp x20, x19, [sp, #0x190] */
    0xa95857f6, /* 608: ldp x22, x21, [sp, #0x180] */
    0xa9575ff8, /* 60c: ldp x24, x23, [sp, #0x170] */
    0xa95667fa, /* 610: ldp x26, x25, [sp, #0x160] */
    0xa9556ffc, /* 614: ldp x28, x27, [sp, #0x150] */
    0x9106c3ff, /* 618: add sp, sp, #0x1b0 */
    0xd65f03c0, /* 61c: ret */
    0x52800098, /* 620: mov w24, #0x4 */
    0x17ffffee, /* 624: b 0x5dc */
    0x94000000, /* 628: bl ___error */
    0xb9800008, /* 62c: ldrsw x8, [x0] */
    0xcb0803e8, /* 630: neg x8, x8 */
    0xb4000068, /* 634: cbz x8, 0x640 */
    0xb100091f, /* 638: cmn x8, #0x2 */
    0x54ffed01, /* 63c: b.ne 0x3dc */
    0x11280722, /* 640: add w2, w25, #0xa01 */
    0xaa1503e0, /* 644: mov x0, x21 */
    0x528e85c1, /* 648: mov w1, #0x742e */
    0x72ae0da1, /* 64c: movk w1, #0x706d, lsl #16 */
    0x97ffff18, /* 650: bl 0x2b0 */
    0xb7ffec40, /* 654: tbnz x0, #0x3f, 0x3dc */
    0xaa0003f7, /* 658: mov x23, x0 */
    0xb4000273, /* 65c: cbz x19, 0x6a8 */
    0xd2800018, /* 660: mov x24, #0x0 */
    0xcb180262, /* 664: sub x2, x19, x24 */
    0x8b1802c1, /* 668: add x1, x22, x24 */
    0xaa1703e0, /* 66c: mov x0, x23 */
    0x94000000, /* 670: bl _write */
    0xb6f80080, /* 674: tbz x0, #0x3f, 0x684 */
    0x94000000, /* 678: bl ___error */
    0xb9800008, /* 67c: ldrsw x8, [x0] */
    0xcb0803e0, /* 680: neg x0, x8 */
    0xf100001f, /* 684: cmp x0, #0x0 */
    0xba44d804, /* 688: ccmn x0, #0x4, #0x4, le */
    0x1a9f17e8, /* 68c: cset w8, eq */
    0x8aa0fc09, /* 690: bic x9, x0, x0, asr #63 */
    0x8b180138, /* 694: add x24, x9, x24 */
    0x7100051f, /* 698: cmp w8, #0x1 */
    0xfa530302, /* 69c: ccmp x24, x19, #0x2, eq */
    0x54fffe23, /* 6a0: b.lo 0x664 */
    0x36000288, /* 6a4: tbz w8, #0x0, 0x6f4 */
    0xaa1703e0, /* 6a8: mov x0, x23 */
    0x94000037, /* 6ac: bl 0x788 */
    0xaa0003f6, /* 6b0: mov x22, x0 */
    0xaa1703e0, /* 6b4: mov x0, x23 */
    0x94000000, /* 6b8: bl _close */
    0x35000200, /* 6bc: cbnz w0, 0x6fc */
    0x340001f6, /* 6c0: cbz w22, 0x6fc */
    0x9102e3e1, /* 6c4: add x1, sp, #0xb8 */
    0x910263e3, /* 6c8: add x3, sp, #0x98 */
    0xaa1503e0, /* 6cc: mov x0, x21 */
    0xaa1503e2, /* 6d0: mov x2, x21 */
    0x94000000, /* 6d4: bl _renameat */
    0x35000120, /* 6d8: cbnz w0, 0x6fc */
    0xaa1503e0, /* 6dc: mov x0, x21 */
    0x9400002a, /* 6e0: bl 0x788 */
    0x528000e8, /* 6e4: mov w8, #0x7 */
    0x7100001f, /* 6e8: cmp w0, #0x0 */
    0x1a9f0118, /* 6ec: csel w24, w8, wzr, eq */
    0x17ffffbb, /* 6f0: b 0x5dc */
    0xaa1703e0, /* 6f4: mov x0, x23 */
    0x94000000, /* 6f8: bl _close */
    0x9102e3e1, /* 6fc: add x1, sp, #0xb8 */
    0xaa1503e0, /* 700: mov x0, x21 */
    0x52800002, /* 704: mov w2, #0x0 */
    0x94000000, /* 708: bl _unlinkat */
    0x36ffe680, /* 70c: tbz w0, #0x1f, 0x3dc */
    0x94000000, /* 710: bl ___error */
    0x17ffff32, /* 714: b 0x3dc */
    0x5280003a, /* 718: mov w26, #0x1 */
    0x528000db, /* 71c: mov w27, #0x6 */
    0x17ffff8d, /* 720: b 0x554 */
    /* generation */
    0xf100c028, /* 724: subs x8, x1, #0x30 */
    0x54000283, /* 728: b.lo 0x778 */
    0xf9400009, /* 72c: ldr x9, [x0] */
    0xd28a68aa, /* 730: mov x10, #0x5345 */
    0xf2a829ca, /* 734: movk x10, #0x414e, lsl #16 */
    0xf2c62a0a, /* 738: movk x10, #0x3150, lsl #32 */
    0xf2e0004a, /* 73c: movk x10, #0x2, lsl #48 */
    0xeb0a013f, /* 740: cmp x9, x10 */
    0x540001a1, /* 744: b.ne 0x778 */
    0xa940a809, /* 748: ldp x9, x10, [x0, #0x8] */
    0xd100054b, /* 74c: sub x11, x10, #0x1 */
    0xf100013f, /* 750: cmp x9, #0x0 */
    0xfa481162, /* 754: ccmp x11, x8, #0x2, ne */
    0x54000102, /* 758: b.hs 0x778 */
    0xd1008028, /* 75c: sub x8, x1, #0x20 */
    0x9100414a, /* 760: add x10, x10, #0x10 */
    0x9aca090b, /* 764: udiv x11, x8, x10 */
    0xeb09017f, /* 768: cmp x11, x9 */
    0x54000061, /* 76c: b.ne 0x778 */
    0x9b0aa168, /* 770: msub x8, x11, x10, x8 */
    0xb4000068, /* 774: cbz x8, 0x780 */
    0xd2800000, /* 778: mov x0, #0x0 */
    0xd65f03c0, /* 77c: ret */
    0xf9400c00, /* 780: ldr x0, [x0, #0x18] */
    0xd65f03c0, /* 784: ret */
    /* settled */
    0xa9be4ff4, /* 788: stp x20, x19, [sp, #-0x20]! */
    0xa9017bfd, /* 78c: stp x29, x30, [sp, #0x10] */
    0x910043fd, /* 790: add x29, sp, #0x10 */
    0xaa0003f3, /* 794: mov x19, x0 */
    0x52800661, /* 798: mov w1, #0x33 */
    0x94000000, /* 79c: bl _fcntl */
    0x37f80060, /* 7a0: tbnz w0, #0x1f, 0x7ac */
    0x2a0003e8, /* 7a4: mov w8, w0 */
    0x14000004, /* 7a8: b 0x7b8 */
    0x94000000, /* 7ac: bl ___error */
    0xb9800008, /* 7b0: ldrsw x8, [x0] */
    0xcb0803e8, /* 7b4: neg x8, x8 */
    0xb1005d1f, /* 7b8: cmn x8, #0x17 */
    0x540000ac, /* 7bc: b.gt 0x7d0 */
    0xb100b51f, /* 7c0: cmn x8, #0x2d */
    0xba591904, /* 7c4: ccmn x8, #0x19, #0x4, ne */
    0x540000e0, /* 7c8: b.eq 0x7e4 */
    0x1400000b, /* 7cc: b 0x7f8 */
    0xb100591f, /* 7d0: cmn x8, #0x16 */
    0x54000080, /* 7d4: b.eq 0x7e4 */
    0xb5000108, /* 7d8: cbnz x8, 0x7f8 */
    0x52800020, /* 7dc: mov w0, #0x1 */
    0x14000007, /* 7e0: b 0x7fc */
    0xaa1303e0, /* 7e4: mov x0, x19 */
    0x94000000, /* 7e8: bl _fsync */
    0x7100001f, /* 7ec: cmp w0, #0x0 */
    0x1a9f17e0, /* 7f0: cset w0, eq */
    0x14000002, /* 7f4: b 0x7fc */
    0x52800000, /* 7f8: mov w0, #0x0 */
    0xa9417bfd, /* 7fc: ldp x29, x30, [sp, #0x10] */
    0xa8c24ff4, /* 800: ldp x20, x19, [sp], #0x20 */
    0xd65f03c0, /* 804: ret */
    /* A concurrent first open of snapshot.lock can report ENOENT on macOS. */
    0xb1000a9f, /* 808: cmn x20, #ENOENT */
    0x54ffdf81, /* 80c: b.ne 0x3fc */
    /* It is asked for up to 8 times in all, and w26 counts what is left. */
    0x528000fa, /* 810: mov w26, #0x7 */
    0xd28d85c1, /* 814: mov x1, #0x6c2e */
    0xf2ac6de1, /* 818: movk x1, #0x636f, lsl #16 */
    0xf2c00d61, /* 81c: movk x1, #0x6b, lsl #32 */
    0x52804028, /* 820: mov w8, #0x201 */
    0x2a080322, /* 824: orr w2, w25, w8 */
    0xaa1503e0, /* 828: mov x0, x21 */
    0x97fffea1, /* 82c: bl 0x2b0 */
    0xaa0003f4, /* 830: mov x20, x0 */
    0xb6ffdcc0, /* 834: tbz x0, #0x3f, 0x3cc */
    0xb1000a9f, /* 838: cmn x20, #ENOENT */
    0x54ffde01, /* 83c: b.ne 0x3fc */
    0x7100075a, /* 840: subs w26, w26, #0x1 */
    0x54fffe81, /* 844: b.ne 0x814 */
    0x17fffeed, /* 848: b 0x3fc */
};
static const ArmJoint store_joint[] = {
    {0x4c, EXTERNAL_SIGACTION},
    {0x5c, EXTERNAL_SIGACTION},
    {0x108, EXTERNAL_OPENAT},
    {0x110, EXTERNAL_ERRNO},
    {0x19c, EXTERNAL_FSTAT},
    {0x1e8, EXTERNAL_READ},
    {0x1f0, EXTERNAL_ERRNO},
    {0x268, EXTERNAL_CLOSE},
    {0x2f8, EXTERNAL_OPENAT},
    {0x300, EXTERNAL_ERRNO},
    {0x3d4, EXTERNAL_FSTAT},
    {0x42c, EXTERNAL_FLOCK},
    {0x43c, EXTERNAL_ERRNO},
    {0x484, EXTERNAL_FSTAT},
    {0x4f4, EXTERNAL_READ},
    {0x4fc, EXTERNAL_ERRNO},
    {0x560, EXTERNAL_CLOSE},
    {0x5c8, EXTERNAL_UNLINKAT},
    {0x5e0, EXTERNAL_CLOSE},
    {0x628, EXTERNAL_ERRNO},
    {0x670, EXTERNAL_WRITE},
    {0x678, EXTERNAL_ERRNO},
    {0x6b8, EXTERNAL_CLOSE},
    {0x6d4, EXTERNAL_RENAMEAT},
    {0x6f8, EXTERNAL_CLOSE},
    {0x708, EXTERNAL_UNLINKAT},
    {0x710, EXTERNAL_ERRNO},
    {0x79c, EXTERNAL_FCNTL},
    {0x7ac, EXTERNAL_ERRNO},
    {0x7e8, EXTERNAL_FSYNC},
};
const ArmPart arm64_store = {store, sizeof store / sizeof *store, store_joint,
                             sizeof store_joint / sizeof *store_joint};
