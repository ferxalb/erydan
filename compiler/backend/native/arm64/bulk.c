/* The copy of many bytes, as every PUT_BYTES has it on ARM64. It asks for and
   leaves the same as the one in x64/bulk.c: the address and the length of what
   is written in x0 and x1, the place in it in x2, the address and the length of
   what is read in x3 and x4, and the answer in x8. It changes no other register
   than these, x5, x6, x7, x9, v0 and the flags. No byte outside of either slice
   is touched, and the two must not share one. */
#include "backend/native/arm64/arm64.h"
const uint32_t arm64_bulk[ARM64_BULK] = {
    0xd2800008, /* 0: mov x8, #0x0 */
    0xeb020021, /* 4: subs x1, x1, x2 */
    0x54000503, /* 8: b.cc a8 */
    0xeb04003f, /* c: cmp x1, x4 */
    0x540004c3, /* 10: b.cc a8 */
    0x8b020000, /* 14: add x0, x0, x2 */
    0xd2800028, /* 18: mov x8, #0x1 */
    0xf100409f, /* 1c: cmp x4, #0x10 */
    0x54000163, /* 20: b.cc 4c */
    0xd1004085, /* 24: sub x5, x4, #0x10 */
    0xd2800002, /* 28: mov x2, #0x0 */
    0x3ce26860, /* 2c: ldr q0, [x3, x2] */
    0x3ca26800, /* 30: str q0, [x0, x2] */
    0x91004042, /* 34: add x2, x2, #0x10 */
    0xeb05005f, /* 38: cmp x2, x5 */
    0x54ffff83, /* 3c: b.cc 2c */
    0x3ce56860, /* 40: ldr q0, [x3, x5] */
    0x3ca56800, /* 44: str q0, [x0, x5] */
    0x14000018, /* 48: b a8 */
    0x361800e4, /* 4c: tbz w4, #3, 68 */
    0xd1002085, /* 50: sub x5, x4, #0x8 */
    0xf9400062, /* 54: ldr x2, [x3] */
    0xf8656866, /* 58: ldr x6, [x3, x5] */
    0xf9000002, /* 5c: str x2, [x0] */
    0xf8256806, /* 60: str x6, [x0, x5] */
    0x14000011, /* 64: b a8 */
    0x361000e4, /* 68: tbz w4, #2, 84 */
    0xd1001085, /* 6c: sub x5, x4, #0x4 */
    0xb9400062, /* 70: ldr w2, [x3] */
    0xb8656866, /* 74: ldr w6, [x3, x5] */
    0xb9000002, /* 78: str w2, [x0] */
    0xb8256806, /* 7c: str w6, [x0, x5] */
    0x1400000a, /* 80: b a8 */
    0xb4000124, /* 84: cbz x4, a8 */
    0xd1000485, /* 88: sub x5, x4, #0x1 */
    0xd341fc87, /* 8c: lsr x7, x4, #1 */
    0x39400062, /* 90: ldrb w2, [x3] */
    0x38656866, /* 94: ldrb w6, [x3, x5] */
    0x38676869, /* 98: ldrb w9, [x3, x7] */
    0x39000002, /* 9c: strb w2, [x0] */
    0x38256806, /* a0: strb w6, [x0, x5] */
    0x38276809, /* a4: strb w9, [x0, x7] */
};
/* The operations that only read bytes, 16 at a time through v0 to v2, by loads
   that need no alignment. Each asks for one or two slices in x0 to x3 and gives
   its answer in x8, and changes no other register than x1, x2, x5, x6, x7, x9,
   v0, v1, v2 and the flags.
     - Fewer than 16 bytes go one at a time. With 16 and more, what is left at
       the end is read once more as the last 16 of the slice. So no byte outside
       of a slice is read, whatever its length and wherever it lies.
     - find has the byte in w2 and where to begin in x3. The bytes that are read
       twice had no match the first time, so the first match is the first one.
     - count has the same. A byte of v2 counts at most 255 rounds before all of
       them are added to x8. */
const uint32_t arm64_find[ARM64_FIND] = {
    0xeb01007f, /* 0: cmp x3, x1 */
    0x9a813068, /* 4: csel x8, x3, x1, lo */
    0x540003c2, /* 8: b.hs 0x80 */
    0x4e010c41, /* c: dup.16b v1, w2 */
    0xcb030026, /* 10: sub x6, x1, x3 */
    0xd1004025, /* 14: sub x5, x1, #0x10 */
    0xf10040df, /* 18: cmp x6, #0x10 */
    0x54000223, /* 1c: b.lo 0x60 */
    0x3ce86800, /* 20: ldr q0, [x0, x8] */
    0x6e218c00, /* 24: cmeq.16b v0, v0, v1 */
    0x0f0c8400, /* 28: shrn.8b v0, v0, #0x4 */
    0x9e660006, /* 2c: fmov x6, d0 */
    0xb5000106, /* 30: cbnz x6, 0x50 */
    0x91004108, /* 34: add x8, x8, #0x10 */
    0xeb05011f, /* 38: cmp x8, x5 */
    0x54ffff29, /* 3c: b.ls 0x20 */
    0xeb01011f, /* 40: cmp x8, x1 */
    0x540001e2, /* 44: b.hs 0x80 */
    0xaa0503e8, /* 48: mov x8, x5 */
    0x17fffff5, /* 4c: b 0x20 */
    0xdac000c6, /* 50: rbit x6, x6 */
    0xdac010c6, /* 54: clz x6, x6 */
    0x8b460908, /* 58: add x8, x8, x6, lsr #2 */
    0x14000009, /* 5c: b 0x80 */
    0x12001c42, /* 60: and w2, w2, #0xff */
    0xeb01011f, /* 64: cmp x8, x1 */
    0x540000c2, /* 68: b.hs 0x80 */
    0x38686806, /* 6c: ldrb w6, [x0, x8] */
    0x6b0200df, /* 70: cmp w6, w2 */
    0x54000060, /* 74: b.eq 0x80 */
    0x91000508, /* 78: add x8, x8, #0x1 */
    0x17fffffa, /* 7c: b 0x64 */
};
const uint32_t arm64_count[ARM64_COUNT] = {
    0xd2800008, /* 0: mov x8, #0x0 */
    0xeb030021, /* 4: subs x1, x1, x3 */
    0x54000369, /* 8: b.ls 0x74 */
    0x4e010c41, /* c: dup.16b v1, w2 */
    0x8b030007, /* 10: add x7, x0, x3 */
    0x92400c29, /* 14: and x9, x1, #0xf */
    0xd344fc25, /* 18: lsr x5, x1, #4 */
    0xb40001e5, /* 1c: cbz x5, 0x58 */
    0x52801fe6, /* 20: mov w6, #0xff */
    0xeb0600bf, /* 24: cmp x5, x6 */
    0x9a8630a5, /* 28: csel x5, x5, x6, lo */
    0xcb051021, /* 2c: sub x1, x1, x5, lsl #4 */
    0x6f00e402, /* 30: movi.2d v2, #0000000000000000 */
    0x3cc104e0, /* 34: ldr q0, [x7], #0x10 */
    0x6e218c00, /* 38: cmeq.16b v0, v0, v1 */
    0x6e208442, /* 3c: sub.16b v2, v2, v0 */
    0xf10004a5, /* 40: subs x5, x5, #0x1 */
    0x54ffff81, /* 44: b.ne 0x34 */
    0x6e303842, /* 48: uaddlv.16b h2, v2 */
    0x1e260046, /* 4c: fmov w6, s2 */
    0x8b060108, /* 50: add x8, x8, x6 */
    0x17fffff1, /* 54: b 0x18 */
    0x12001c42, /* 58: and w2, w2, #0xff */
    0xb40000c9, /* 5c: cbz x9, 0x74 */
    0x384014e6, /* 60: ldrb w6, [x7], #0x1 */
    0x6b0200df, /* 64: cmp w6, w2 */
    0x9a881508, /* 68: cinc x8, x8, eq */
    0xd1000529, /* 6c: sub x9, x9, #0x1 */
    0x17fffffb, /* 70: b 0x5c */
};
const uint32_t arm64_eq[ARM64_EQ] = {
    0xd2800008, /* 0: mov x8, #0x0 */
    0xeb03003f, /* 4: cmp x1, x3 */
    0x54000341, /* 8: b.ne 0x70 */
    0xd2800006, /* c: mov x6, #0x0 */
    0xf1004025, /* 10: subs x5, x1, #0x10 */
    0x540001c3, /* 14: b.lo 0x4c */
    0x3ce66800, /* 18: ldr q0, [x0, x6] */
    0x3ce66841, /* 1c: ldr q1, [x2, x6] */
    0x6e218c00, /* 20: cmeq.16b v0, v0, v1 */
    0x6e31a800, /* 24: uminv.16b b0, v0 */
    0x1e260007, /* 28: fmov w7, s0 */
    0x34000227, /* 2c: cbz w7, 0x70 */
    0x910040c6, /* 30: add x6, x6, #0x10 */
    0xeb0500df, /* 34: cmp x6, x5 */
    0x54ffff09, /* 38: b.ls 0x18 */
    0xeb0100df, /* 3c: cmp x6, x1 */
    0x54000162, /* 40: b.hs 0x6c */
    0xaa0503e6, /* 44: mov x6, x5 */
    0x17fffff4, /* 48: b 0x18 */
    0xeb0100df, /* 4c: cmp x6, x1 */
    0x540000e2, /* 50: b.hs 0x6c */
    0x38666805, /* 54: ldrb w5, [x0, x6] */
    0x38666847, /* 58: ldrb w7, [x2, x6] */
    0x910004c6, /* 5c: add x6, x6, #0x1 */
    0x6b0700bf, /* 60: cmp w5, w7 */
    0x54ffff40, /* 64: b.eq 0x4c */
    0x14000002, /* 68: b 0x70 */
    0xd2800028, /* 6c: mov x8, #0x1 */
};
const uint32_t arm64_prefix[ARM64_PREFIX] = {
    0xd2800008, /* 0: mov x8, #0x0 */
    0xeb03003f, /* 4: cmp x1, x3 */
    0x54000343, /* 8: b.lo 0x70 */
    0xd2800006, /* c: mov x6, #0x0 */
    0xf1004065, /* 10: subs x5, x3, #0x10 */
    0x540001c3, /* 14: b.lo 0x4c */
    0x3ce66800, /* 18: ldr q0, [x0, x6] */
    0x3ce66841, /* 1c: ldr q1, [x2, x6] */
    0x6e218c00, /* 20: cmeq.16b v0, v0, v1 */
    0x6e31a800, /* 24: uminv.16b b0, v0 */
    0x1e260007, /* 28: fmov w7, s0 */
    0x34000227, /* 2c: cbz w7, 0x70 */
    0x910040c6, /* 30: add x6, x6, #0x10 */
    0xeb0500df, /* 34: cmp x6, x5 */
    0x54ffff09, /* 38: b.ls 0x18 */
    0xeb0300df, /* 3c: cmp x6, x3 */
    0x54000162, /* 40: b.hs 0x6c */
    0xaa0503e6, /* 44: mov x6, x5 */
    0x17fffff4, /* 48: b 0x18 */
    0xeb0300df, /* 4c: cmp x6, x3 */
    0x540000e2, /* 50: b.hs 0x6c */
    0x38666805, /* 54: ldrb w5, [x0, x6] */
    0x38666847, /* 58: ldrb w7, [x2, x6] */
    0x910004c6, /* 5c: add x6, x6, #0x1 */
    0x6b0700bf, /* 60: cmp w5, w7 */
    0x54ffff40, /* 64: b.eq 0x4c */
    0x14000002, /* 68: b 0x70 */
    0xd2800028, /* 6c: mov x8, #0x1 */
};
/* What begins a word is no blank and has one before it: `ext` puts the answers
   of 16 bytes one place up, behind the last one before them. Each round adds at
   most 1 to a byte of v2. */
const uint32_t arm64_words[ARM64_WORDS] = {
    0xd2800008, /* 0: mov x8, #0x0 */
    0xeb01007f, /* 4: cmp x3, x1 */
    0x54000682, /* 8: b.hs 0xd8 */
    0x12001c42, /* c: and w2, w2, #0xff */
    0x52800406, /* 10: mov w6, #0x20 */
    0x51002445, /* 14: sub w5, w2, #0x9 */
    0x710014bf, /* 18: cmp w5, #0x5 */
    0x7a462044, /* 1c: ccmp w2, w6, #0x4, hs */
    0x1a9f17e2, /* 20: cset w2, eq */
    0x8b030007, /* 24: add x7, x0, x3 */
    0xcb030021, /* 28: sub x1, x1, x3 */
    0x92400c29, /* 2c: and x9, x1, #0xf */
    0xd344fc25, /* 30: lsr x5, x1, #4 */
    0xb40003a5, /* 34: cbz x5, 0xa8 */
    0x4f01e404, /* 38: movi.16b v4, #0x20 */
    0x4f00e525, /* 3c: movi.16b v5, #0x9 */
    0x4f00e486, /* 40: movi.16b v6, #0x4 */
    0x4b0203e6, /* 44: neg w6, w2 */
    0x4e010cc3, /* 48: dup.16b v3, w6 */
    0x52801fe6, /* 4c: mov w6, #0xff */
    0xeb0600bf, /* 50: cmp x5, x6 */
    0x9a8630a6, /* 54: csel x6, x5, x6, lo */
    0xcb0600a5, /* 58: sub x5, x5, x6 */
    0x6f00e402, /* 5c: movi.2d v2, #0000000000000000 */
    0x3cc104e0, /* 60: ldr q0, [x7], #0x10 */
    0x6e248c01, /* 64: cmeq.16b v1, v0, v4 */
    0x6e258400, /* 68: sub.16b v0, v0, v5 */
    0x6e266c07, /* 6c: umin.16b v7, v0, v6 */
    0x6e278c00, /* 70: cmeq.16b v0, v0, v7 */
    0x4ea11c00, /* 74: orr.16b v0, v0, v1 */
    0x6e007861, /* 78: ext.16b v1, v3, v0, #0xf */
    0x4ea01c03, /* 7c: mov.16b v3, v0 */
    0x4e601c20, /* 80: bic.16b v0, v1, v0 */
    0x6e208442, /* 84: sub.16b v2, v2, v0 */
    0xf10004c6, /* 88: subs x6, x6, #0x1 */
    0x54fffea1, /* 8c: b.ne 0x60 */
    0x6e303842, /* 90: uaddlv.16b h2, v2 */
    0x1e260046, /* 94: fmov w6, s2 */
    0x8b060108, /* 98: add x8, x8, x6 */
    0xb5fffd85, /* 9c: cbnz x5, 0x4c */
    0x0e1f3c62, /* a0: umov.b w2, v3[15] */
    0x12000042, /* a4: and w2, w2, #0x1 */
    0x52800401, /* a8: mov w1, #0x20 */
    0xb4000169, /* ac: cbz x9, 0xd8 */
    0x384014e5, /* b0: ldrb w5, [x7], #0x1 */
    0x510024a6, /* b4: sub w6, w5, #0x9 */
    0x710014df, /* b8: cmp w6, #0x5 */
    0x7a4120a4, /* bc: ccmp w5, w1, #0x4, hs */
    0x1a9f17e6, /* c0: cset w6, eq */
    0x0a260045, /* c4: bic w5, w2, w6 */
    0x8b050108, /* c8: add x8, x8, x5 */
    0x2a0603e2, /* cc: mov w2, w6 */
    0xd1000529, /* d0: sub x9, x9, #0x1 */
    0x17fffff6, /* d4: b 0xac */
};
/* Two loads that lie one apart, so that each place has both of its bytes. */
const uint32_t arm64_pair[ARM64_PAIR] = {
    0xaa0103e8, /* 0: mov x8, x1 */
    0xeb01007f, /* 4: cmp x3, x1 */
    0x54000562, /* 8: b.hs 0xb4 */
    0xd1000421, /* c: sub x1, x1, #0x1 */
    0xeb01007f, /* 10: cmp x3, x1 */
    0x54000502, /* 14: b.hs 0xb4 */
    0x53083c45, /* 18: ubfx w5, w2, #8, #8 */
    0x12001c42, /* 1c: and w2, w2, #0xff */
    0x91000407, /* 20: add x7, x0, #0x1 */
    0xcb030026, /* 24: sub x6, x1, x3 */
    0xf10040df, /* 28: cmp x6, #0x10 */
    0x540002e3, /* 2c: b.lo 0x88 */
    0x4e010c41, /* 30: dup.16b v1, w2 */
    0x4e010ca2, /* 34: dup.16b v2, w5 */
    0xd1004029, /* 38: sub x9, x1, #0x10 */
    0x3ce36800, /* 3c: ldr q0, [x0, x3] */
    0x3ce368e3, /* 40: ldr q3, [x7, x3] */
    0x6e218c00, /* 44: cmeq.16b v0, v0, v1 */
    0x6e228c63, /* 48: cmeq.16b v3, v3, v2 */
    0x4e231c00, /* 4c: and.16b v0, v0, v3 */
    0x0f0c8400, /* 50: shrn.8b v0, v0, #0x4 */
    0x9e660006, /* 54: fmov x6, d0 */
    0xb5000106, /* 58: cbnz x6, 0x78 */
    0x91004063, /* 5c: add x3, x3, #0x10 */
    0xeb09007f, /* 60: cmp x3, x9 */
    0x54fffec9, /* 64: b.ls 0x3c */
    0xeb01007f, /* 68: cmp x3, x1 */
    0x54000242, /* 6c: b.hs 0xb4 */
    0xaa0903e3, /* 70: mov x3, x9 */
    0x17fffff2, /* 74: b 0x3c */
    0xdac000c6, /* 78: rbit x6, x6 */
    0xdac010c6, /* 7c: clz x6, x6 */
    0x8b460868, /* 80: add x8, x3, x6, lsr #2 */
    0x1400000c, /* 84: b 0xb4 */
    0x38636806, /* 88: ldrb w6, [x0, x3] */
    0x6b0200df, /* 8c: cmp w6, w2 */
    0x54000081, /* 90: b.ne 0xa0 */
    0x386368e6, /* 94: ldrb w6, [x7, x3] */
    0x6b0500df, /* 98: cmp w6, w5 */
    0x540000a0, /* 9c: b.eq 0xb0 */
    0x91000463, /* a0: add x3, x3, #0x1 */
    0xeb01007f, /* a4: cmp x3, x1 */
    0x54ffff03, /* a8: b.lo 0x88 */
    0x14000002, /* ac: b 0xb4 */
    0xaa0303e8, /* b0: mov x8, x3 */
};
