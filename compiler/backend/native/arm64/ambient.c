/* What a program for ARM64 on macOS has for std::random, std::time and
   std::config (ADR 039). x64/ambient.c says what each routine promises. Here
   the operands are in x0 to x3 and the result is in x8, and they keep x19 to x29
   and the stack. They were written as instructions, from no other language.
   check/runtimes.c knows each by its digest. */
#include "backend/native/arm64/arm64.h"
static const uint32_t entropy[] = {
    0xa9bd7bfd, /* 0: stp x29, x30, [sp, #-0x30]! */
    0xa90153f3, /* 4: stp x19, x20, [sp, #0x10] */
    0xa9025bf5, /* 8: stp x21, x22, [sp, #0x20] */
    0xaa0003f3, /* c: mov x19, x0 */
    0xaa0103f4, /* 10: mov x20, x1 */
    0xaa0003f5, /* 14: mov x21, x0 */
    0xaa0103f6, /* 18: mov x22, x1 */
    0xb40001f4, /* 1c: cbz x20, 0x58 */
    0x52802008, /* 20: mov w8, #0x100 */
    0xeb08029f, /* 24: cmp x20, x8 */
    0x9a883281, /* 28: csel x1, x20, x8, lo */
    0xaa1303e0, /* 2c: mov x0, x19 */
    0x8b010273, /* 30: add x19, x19, x1 */
    0xcb010294, /* 34: sub x20, x20, x1 */
    0x94000000, /* 38: bl 0x38 */
    0x34ffff00, /* 3c: cbz w0, 0x1c */
    0xb4000096, /* 40: cbz x22, 0x50 */
    0xd10006d6, /* 44: sub x22, x22, #0x1 */
    0x38366abf, /* 48: strb wzr, [x21, x22] */
    0x17fffffd, /* 4c: b 0x40 */
    0xd2c000e8, /* 50: mov x8, #0x700000000 */
    0x14000002, /* 54: b 0x5c */
    0xaa1603e8, /* 58: mov x8, x22 */
    0xa9425bf5, /* 5c: ldp x21, x22, [sp, #0x20] */
    0xa94153f3, /* 60: ldp x19, x20, [sp, #0x10] */
    0xa8c37bfd, /* 64: ldp x29, x30, [sp], #0x30 */
    0xd65f03c0, /* 68: ret */
};
static const uint32_t wall_clock[] = {
    0xd10083ff, /* 0: sub sp, sp, #0x20 */
    0xa9017bfd, /* 4: stp x29, x30, [sp, #0x10] */
    0x52800000, /* 8: mov w0, #0x0 */
    0x910003e1, /* c: mov x1, sp */
    0x94000000, /* 10: bl 0x10 */
    0x35000160, /* 14: cbnz w0, 0x40 */
    0xa94027e8, /* 18: ldp x8, x9, [sp] */
    0xd29f412a, /* 1c: mov x10, #0xfa09 */
    0xf2a9704a, /* 20: movk x10, #0x4b82, lsl #16 */
    0xf2c0008a, /* 24: movk x10, #0x4, lsl #32 */
    0xeb0a011f, /* 28: cmp x8, x10 */
    0x540000a2, /* 2c: b.hs 0x40 */
    0x5299400a, /* 30: mov w10, #0xca00 */
    0x72a7734a, /* 34: movk w10, #0x3b9a, lsl #16 */
    0x9b0a2508, /* 38: madd x8, x8, x10, x9 */
    0x14000002, /* 3c: b 0x44 */
    0xd2800008, /* 40: mov x8, #0x0 */
    0xa9417bfd, /* 44: ldp x29, x30, [sp, #0x10] */
    0x910083ff, /* 48: add sp, sp, #0x20 */
    0xd65f03c0, /* 4c: ret */
};
static const uint32_t setting[] = {
    0xd1000428, /* 0: sub x8, x1, #0x1 */
    0xf100fd1f, /* 4: cmp x8, #0x3f */
    0x54000928, /* 8: b.hi 0x12c */
    0xd2800008, /* c: mov x8, #0x0 */
    0x38686809, /* 10: ldrb w9, [x0, x8] */
    0x71017d3f, /* 14: cmp w9, #0x5f */
    0x54000100, /* 18: b.eq 0x38 */
    0x5101052a, /* 1c: sub w10, w9, #0x41 */
    0x7100655f, /* 20: cmp w10, #0x19 */
    0x540000a9, /* 24: b.ls 0x38 */
    0x5100c12a, /* 28: sub w10, w9, #0x30 */
    0x7100255f, /* 2c: cmp w10, #0x9 */
    0x540007e8, /* 30: b.hi 0x12c */
    0xb40007c8, /* 34: cbz x8, 0x12c */
    0x91000508, /* 38: add x8, x8, #0x1 */
    0xeb01011f, /* 3c: cmp x8, x1 */
    0x54fffe83, /* 40: b.lo 0x10 */
    0xf1001c3f, /* 44: cmp x1, #0x7 */
    0x54000163, /* 48: b.lo 0x74 */
    0xb9400008, /* 4c: ldr w8, [x0] */
    0x528a48a9, /* 50: mov w9, #0x5245 */
    0x72a88b29, /* 54: movk w9, #0x4459, lsl #16 */
    0x6b09011f, /* 58: cmp w8, w9 */
    0x540000c1, /* 5c: b.ne 0x74 */
    0xb8403008, /* 60: ldur w8, [x0, #0x3] */
    0x52882889, /* 64: mov w9, #0x4144 */
    0x72abe9c9, /* 68: movk w9, #0x5f4e, lsl #16 */
    0x6b09011f, /* 6c: cmp w8, w9 */
    0x540005e0, /* 70: b.eq 0x12c */
    0xa9bd7bfd, /* 74: stp x29, x30, [sp, #-0x30]! */
    0xa90107e0, /* 78: stp x0, x1, [sp, #0x10] */
    0xa9020fe2, /* 7c: stp x2, x3, [sp, #0x20] */
    0x94000000, /* 80: bl 0x80 */
    0xf9400008, /* 84: ldr x8, [x0] */
    0xa94107e0, /* 88: ldp x0, x1, [sp, #0x10] */
    0xa9420fe2, /* 8c: ldp x2, x3, [sp, #0x20] */
    0xa8c37bfd, /* 90: ldp x29, x30, [sp], #0x30 */
    0xb4000488, /* 94: cbz x8, 0x124 */
    0xf8408509, /* 98: ldr x9, [x8], #0x8 */
    0xb4000449, /* 9c: cbz x9, 0x124 */
    0xd280000a, /* a0: mov x10, #0x0 */
    0x386a680b, /* a4: ldrb w11, [x0, x10] */
    0x386a692c, /* a8: ldrb w12, [x9, x10] */
    0x6b0c017f, /* ac: cmp w11, w12 */
    0x54ffff41, /* b0: b.ne 0x98 */
    0x9100054a, /* b4: add x10, x10, #0x1 */
    0xeb01015f, /* b8: cmp x10, x1 */
    0x54ffff43, /* bc: b.lo 0xa4 */
    0x386a692b, /* c0: ldrb w11, [x9, x10] */
    0x7100f57f, /* c4: cmp w11, #0x3d */
    0x54fffe81, /* c8: b.ne 0x98 */
    0x8b0a0129, /* cc: add x9, x9, x10 */
    0x91000529, /* d0: add x9, x9, #0x1 */
    0xd2800000, /* d4: mov x0, #0x0 */
    0x3860692b, /* d8: ldrb w11, [x9, x0] */
    0x340000cb, /* dc: cbz w11, 0xf4 */
    0x91000400, /* e0: add x0, x0, #0x1 */
    0xf140401f, /* e4: cmp x0, #0x10, lsl #12 */
    0x54ffff89, /* e8: b.ls 0xd8 */
    0xd2c00068, /* ec: mov x8, #0x300000000 */
    0xd65f03c0, /* f0: ret */
    0xeb03001f, /* f4: cmp x0, x3 */
    0x54000128, /* f8: b.hi 0x11c */
    0xd280000a, /* fc: mov x10, #0x0 */
    0xeb00015f, /* 100: cmp x10, x0 */
    0x540000a2, /* 104: b.hs 0x118 */
    0x386a692b, /* 108: ldrb w11, [x9, x10] */
    0x382a684b, /* 10c: strb w11, [x2, x10] */
    0x9100054a, /* 110: add x10, x10, #0x1 */
    0x17fffffb, /* 114: b 0x100 */
    0x14000007, /* 118: b 0x134 */
    0xb25f0008, /* 11c: orr x8, x0, #0x200000000 */
    0xd65f03c0, /* 120: ret */
    0xd2c00028, /* 124: mov x8, #0x100000000 */
    0xd65f03c0, /* 128: ret */
    0xd2c00088, /* 12c: mov x8, #0x400000000 */
    0xd65f03c0, /* 130: ret */
    0xaa0003e8, /* 134: mov x8, x0 */
    0xd65f03c0, /* 138: ret */
};
static const ArmJoint random_joint[] = {{0x38, EXTERNAL_GETENTROPY}},
                      time_joint[] = {{0x10, EXTERNAL_CLOCK}},
                      environment_joint[] = {{0x80, EXTERNAL_ENVIRON}};
static const ArmPart parts[3] = {
    {entropy, sizeof entropy / sizeof *entropy, random_joint, 1},
    {wall_clock, sizeof wall_clock / sizeof *wall_clock, time_joint, 1},
    {setting, sizeof setting / sizeof *setting, environment_joint, 1}};
bool arm64_ambient(Code *c, Needs needs, uint32_t routine[ROUTINES]) {
  const bool wanted[3] = {needs.entropy, needs.wall_clock, needs.setting};
  for (unsigned k = 0; k < 3; k++) {
    const ArmPart *part = &parts[k];
    if (!wanted[k])
      continue;
    if (!code_reserve(c, 4 * part->words, 1))
      return false;
    for (uint32_t w = 0; w < part->words; w++)
      for (unsigned b = 0; b < 4; b++)
        c->text[c->size + 4 * w + b] = (unsigned char)(part->word[w] >> (8 * b));
    c->links[c->nlinks++] =
        (Link){c->size + part->joint->at,
               LINK_EXTERNAL((uint32_t)part->joint->external)};
    routine[ROUTINE_ENTROPY + k] = c->size;
    c->size += 4 * part->words;
  }
  return true;
}
